/* LOCAL ONLY: forced into every source of the macOS VST2 build (-include). macOS's pthread_setname_np names only the calling
 * thread (one argument); the wrapper calls the two-argument form with pthread_self(). */
#include <pthread.h>
#define pthread_setname_np(t, n) pthread_setname_np(n)
