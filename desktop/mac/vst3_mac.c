/* LOCAL ONLY (PluginTemplate/desktop): the entry points a macOS VST3 host calls on a bundle (bundleEntry / bundleExit), the
 * same as the Linux ones in the platform's vst3_wrap.c */
int ModuleEntry(void *handle);
int ModuleExit(void);
__attribute__((visibility("default"))) int bundleEntry(void *ref) { return ModuleEntry(ref); }
__attribute__((visibility("default"))) int bundleExit(void) { return ModuleExit(); }
