#!/usr/bin/env python3
"""Several skins in one plugin (CTRL MixBus 2.2.1's way, shared by the CTRL plugins that ship them): ASHEVILLE (the default), BETA
and MANAGER (2026-11-27).

vst.json builds ASHEVILLE from layout.conf; the plugin's tools/skin_post.py then calls make(skin_dir), which builds each other skin
from layout_<skin>.conf the same way the platform builds layout.conf (shadow_skin.write_skin), runs skin_post.py on it with
SKIN=<skin> and SKIN_POST_ONLY=1 in the environment (so it does its usual post-processing and no more), and merges them all
with the platform's tools/make_skinset.py:
    Plugin Skins/asheville/    Plugin Skins/beta/    Plugin Skins/manager/    the active skin's TUI.json and Q-Links files at the
    top    ui.txt
The engine's SKIN menu (src/ctrl/ctrl_skin.h) copies the picked skin's files up. Every layout must declare the same menus (popups)
in the same order: each adds a hidden "<key>__open" parameter, numbered in layout order.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
def _skins():
    """The plugin's skins: its tools/gen_layout.py SKINS (= the SKIN parameter's options, the folder names; the first is the main build)."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    try:
        import gen_layout
        return tuple(gen_layout.SKINS)
    except (ImportError, AttributeError):
        return ("asheville", "beta", "manager")


SKINS = _skins()


def _active():
    """(2026-11-27, the user: MANAGER is every plugin's default) the skin a fresh install shows: gen_layout.DEFAULT_SKIN, else the
    first. The main build is still SKINS[0]'s layout.conf; only which skin is copied up and named in ui.txt changes."""
    try:
        import gen_layout
        return getattr(gen_layout, "DEFAULT_SKIN", SKINS[0])
    except ImportError:
        return SKINS[0]


ACTIVE = _active()


def upstream_tools():
    for d in (os.environ.get("MPC_VST_PLUGINS", ""), "/mv", os.path.join(ROOT, "third_party", "mpc-vst-plugins"),
              os.path.join(ROOT, "..", "mpc-vst-plugins")):
        if d and os.path.isfile(os.path.join(d, "tools", "shadow_skin.py")):
            return os.path.join(d, "tools")
    sys.exit("skinset: mpc-vst-plugins not found (set MPC_VST_PLUGINS)")


def post_only():
    """1 inside the BETA build's own skin_post run: do the usual post-processing, not the skin set."""
    return bool(os.environ.get("SKIN_POST_ONLY"))


def build_other(skin, work, post_script):
    """Skin skin (not the first) from layout_<skin>.conf, post-processed; returns its folder."""
    tools = upstream_tools()
    sys.path.insert(0, tools)
    import params as UP
    import shadow_skin
    cfg = json.load(open(os.path.join(ROOT, "vst.json"), encoding="utf-8"))
    src, _ = UP.source(cfg)
    plist, _ = UP.load(os.path.join(ROOT, src))
    layout = os.path.join(ROOT, "layout_%s.conf" % skin)
    plist = plist + shadow_skin.popup_params(layout, plist)
    art = os.environ.get("SHADOW_ART") or os.path.join(tools, "html_art.py")
    built = shadow_skin.write_skin(work, cfg["vendor"], cfg["name"], layout, plist, art, version=cfg.get("version", 1000))
    env = dict(os.environ, SKIN=skin, SKIN_POST_ONLY="1")
    subprocess.run([sys.executable, post_script, built], cwd=ROOT, env=env, check=True)
    return built


def make(skin_dir, post_script):
    """skin_dir: the main (first skin's) build's folder holding Plugin Skins/; post_script: the plugin's skin_post.py."""
    tools = upstream_tools()
    main_ps = os.path.join(skin_dir, "Plugin Skins")
    work = tempfile.mkdtemp(prefix="skinset-")
    try:
        others = {k: build_other(k, os.path.join(work, k + "-build"), post_script) for k in SKINS[1:]}
        first = os.path.join(work, SKINS[0])
        shutil.copytree(main_ps, first)
        for f in os.listdir(main_ps):                       # the top level holds only the active copy afterwards
            p = os.path.join(main_ps, f)
            shutil.rmtree(p) if os.path.isdir(p) else os.remove(p)
        subprocess.run([sys.executable, os.path.join(tools, "make_skinset.py"), "-o", main_ps, "%s=%s" % (SKINS[0], first)] +
                       ["%s=%s" % (k, os.path.join(d, "Plugin Skins")) for k, d in others.items()] + ["--active", ACTIVE], check=True)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("skinset: %d files the skins share kept once, at the top of Plugin Skins/" % share_identical(main_ps))


def share_identical(ps):
    """A file two or more skins have, the same byte for byte in every skin that has it (meters, readouts, wavetable pictures, the
    logo), kept once at the top of Plugin Skins/, and every TUI.json pointing there: the skin set much smaller. The switching files
    (TUI.json, Q-Links) stay per skin."""
    import filecmp
    import re
    keep = ("TUI.json", "Q-Links.json", "Q-Links - 8by1.json", "ui.txt")
    dirs = [os.path.join(ps, k) for k in SKINS]
    moved = []
    for f in sorted(set().union(*(os.listdir(d) for d in dirs))):
        have = [os.path.join(d, f) for d in dirs if os.path.isfile(os.path.join(d, f))]
        if f in keep or len(have) < 2 or os.path.exists(os.path.join(ps, f)):
            continue
        if all(filecmp.cmp(have[0], h, shallow=False) for h in have[1:]):
            shutil.move(have[0], os.path.join(ps, f))
            for h in have[1:]:
                os.remove(h)
            moved.append(f)
    if moved:
        names = set(moved)
        pat = re.compile(r'"(?:%s)/([^"/]+)"' % "|".join(SKINS))
        for path in [os.path.join(ps, "TUI.json")] + [os.path.join(d, "TUI.json") for d in dirs]:
            text = open(path, encoding="utf-8").read()
            text = pat.sub(lambda m: '"%s"' % m.group(1) if m.group(1) in names else m.group(0), text)
            open(path, "w", encoding="utf-8").write(text)
    return len(moved)
