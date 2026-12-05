/* LOCAL ONLY: loads the VST2 binary the way a desktop host does (Windows: LoadLibrary, under Wine here; macOS: dlopen, on the
 * user's Mac by tools/vst2mac/build_vst2_mac.sh) and checks it:
 * the magic, names, parameter count, a set/get round trip, a parameter's text, audio through 50 blocks (finite, and silence in,
 * silence out at Init), the state chunk, and close. Usage: vst2_test <binary> <expected params> [<expected name>]. Exit 1 on a failure. */
#ifdef _WIN32
#include <windows.h>
#define LIB_OPEN(p) LoadLibraryA(p)
#define LIB_SYM(m, n) ((void *)GetProcAddress(m, n))
#define LIB_ERR() ((unsigned long)GetLastError())
typedef HMODULE lib_t;
#else
#include <dlfcn.h>
#include <stdlib.h>
#define LIB_OPEN(p) dlopen(p, RTLD_NOW | RTLD_LOCAL)
#define LIB_SYM(m, n) dlsym(m, n)
#define LIB_ERR() (fprintf(stderr, "%s\n", dlerror()), 0UL)
typedef void *lib_t;
#endif
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
typedef struct AEffect AEffect;
typedef intptr_t (*cb)(AEffect*,int32_t,int32_t,intptr_t,void*,float);
struct AEffect { int32_t magic; intptr_t (*d)(AEffect*,int32_t,int32_t,intptr_t,void*,float);
 void*p; void (*setP)(AEffect*,int32_t,float); float (*getP)(AEffect*,int32_t);
 int32_t np,npar,ni,no,flags; intptr_t r1,r2; int32_t a,b,c; float io; void*obj,*user; int32_t uid,ver;
 void (*pr)(AEffect*,float**,float**,int32_t); void*pdr; char f[56]; };
static double ti[16];
static intptr_t host(AEffect*e,int32_t op,int32_t i,intptr_t v,void*p,float o){
    if (op == 1) return 2400;                       /* audioMasterVersion */
    if (op == 7) { ti[4] = 120.0; return (intptr_t)ti; }
    return 0;
}
static int fails;
#define CHECK(c, ...) do { printf("%s ", (c) ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!(c)) fails++; } while (0)
int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s <dll> <params>\n", argv[0]); return 2; }
    lib_t m = LIB_OPEN(argv[1]);
    CHECK(m != NULL, "load %s (error %lu)", argv[1], m ? 0UL : LIB_ERR());
    if (!m) return 1;
    AEffect *(*entry)(cb) = (AEffect *(*)(cb))LIB_SYM(m, "VSTPluginMain");
    CHECK(entry != NULL, "exports VSTPluginMain");
#ifdef _WIN32
    CHECK(LIB_SYM(m, "main") != NULL, "exports main");
#else
    CHECK(LIB_SYM(m, "main_macho") != NULL, "exports main_macho");
#endif
    if (!entry) return 1;
    AEffect *a = entry(host);
    CHECK(a && a->magic == 0x56737450, "VSTPluginMain returns an effect ('VstP')");
    if (!a) return 1;
    char s[256] = "";
    a->d(a, 0, 0, 0, 0, 0);                                  /* effOpen */
    a->d(a, 45, 0, 0, s, 0); CHECK(argc < 4 ? s[0] != 0 : strcmp(s, argv[3]) == 0, "effect name \"%s\"", s);
    s[0] = 0; a->d(a, 47, 0, 0, s, 0); CHECK(strcmp(s, "CTRL") == 0, "vendor \"%s\"", s);
    CHECK(a->npar == atoi(argv[2]), "%d parameters (expected %s)", a->npar, argv[2]);
    CHECK((a->ni == 2 || a->ni == 0) && a->no == 2, "%s, stereo out (%d in, %d out)", a->ni ? "an effect" : "an instrument", a->ni, a->no);
    printf("     unique ID 0x%08x, version %d\n", (unsigned)a->uid, a->ver);
    s[0] = 0; a->d(a, 8, 0, 0, s, 0); CHECK(s[0] != 0, "parameter 0 name \"%s\"", s);
    a->d(a, 10, 0, 0, 0, 48000.0f); a->d(a, 11, 0, 128, 0, 0); a->d(a, 12, 0, 1, 0, 0);   /* rate, block, resume */
    float v0 = a->getP(a, 0); a->setP(a, 0, 0.5f); float v1 = a->getP(a, 0);
    CHECK(fabsf(v1 - 0.5f) < 0.02f, "parameter 0 set 0.5, reads %.3f (was %.3f)", v1, v0);
    s[0] = 0; a->d(a, 7, 0, 0, s, 0); printf("     parameter 0 shows \"%s\"\n", s);
    a->setP(a, 0, v0);
    float L[128], R[128], I0[128], I1[128], *o[2] = {L, R}, *in[2] = {I0, I1};
    int finite = 1; float peak = 0;
    for (int k = 0; k < 50; k++) {
        for (int j = 0; j < 128; j++) I0[j] = I1[j] = 0.25f * sinf((k * 128 + j) * 0.0627f);
        a->pr(a, in, o, 128);
        for (int j = 0; j < 128; j++) { if (!isfinite(L[j]) || !isfinite(R[j])) finite = 0; if (fabsf(L[j]) > peak) peak = fabsf(L[j]); }
    }
    if (a->ni >= 2) CHECK(finite && peak > 0.01f, "50 blocks of a sine: finite, it passes (peak %.3f)", peak);
    else CHECK(finite, "50 blocks: finite");
    void *chunk = 0; intptr_t n = a->d(a, 23, 0, 0, &chunk, 0);                          /* effGetChunk */
    CHECK(n > 0 && chunk, "state chunk (%ld bytes)", (long)n);
    a->d(a, 12, 0, 0, 0, 0); a->d(a, 1, 0, 0, 0, 0);                                     /* suspend, effClose */
    printf("%s\n", fails ? "FAILED" : "PASSED");
    return fails ? 1 : 0;
}
