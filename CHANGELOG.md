# Changelog

## 1.0.1 (development)

Started from PluginTemplate (the CTRL MixBus house style).

MPC OS 3.10.1 (2026-11-12): `tools/make_release.sh` also writes the folder-only zips for `<drive>/VST2 Plugins/`
(`tools/vst2_zips.py`), and the wrapper reports screen updates from its own thread (`DISPLAY_REV_THREAD`); upstream pinned at 20f91bf.

House style (2026-11-12, the user's call, from CTRL Giant): switches are rounded square buttons reading ON (`tools/gen_switch_art.py`);
every button rounded and flat (palette `BTN_*`); menus' options `OPTION`, a closed menu a rounded dark box with no border, a plain
menu no wider than its field (`narrow_popup()`), and a tap outside an open menu closes it (`tools/skin_post.py`, vst.json
"skin_post").

House rule (2026-11-11, from CTRL Giant): control names are drawn by the page (`knob()`, `switch()`: `ns=0` and a `text` line),
saying only what the control does. The parameter's display name stays complete for MPC's lists and the OLED screens.
