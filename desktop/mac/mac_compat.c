/* LOCAL ONLY: the older macOS VST2 entry point name some hosts look for, the same as VSTPluginMain */
void *VSTPluginMain(void *master);
__attribute__((visibility("default"))) void *main_macho(void *master) { return VSTPluginMain(master); }
