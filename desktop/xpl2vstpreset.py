#!/usr/bin/env python3
"""MPC preset files (.xpl, saved from a CTRL plugin on the MPC) to VST3 presets (.vstpreset) for the desktop VST3 builds.

    python3 xpl2vstpreset.py [--windows | --mac-linux] <file.xpl or folder> ... [-o <out folder>]

Each .xpl holds the plugin's own settings text (the VST2 state the MPC saved: an fxb bank chunk "CcnK"/"FBCh", or a program
chunk "FPCh", in the MPC's base64). The VST3 build saves the same text behind its own header line, so the preset loads the same
sound. A DAW matches a .vstpreset to its plugin by the class ID written in it as text, which Windows writes in a different byte
order: --windows for Windows DAWs, --mac-linux for macOS and Linux ones (default: the system this runs on). The plugin's name,
vendor and ID come from the .xpl itself. Put the presets in the DAW's VST3 preset folder, usually:
  Windows  Documents\\VST3 Presets\\<vendor>\\<plugin>\\
  macOS    ~/Library/Audio/Presets/<vendor>/<plugin>/
  Linux    ~/.vst3/presets/<vendor>/<plugin>/
or load one from the DAW's preset menu for the plugin. (LOCAL ONLY: PluginTemplate/desktop, 2026-12-01.)
"""
import os
import re
import struct
import sys
from xml.sax.saxutils import escape

T = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"


def b64dec(s):
    """The MPC's (JUCE's) base64: '<size>.' then 6-bit groups, least significant bits first."""
    size, data = s.split(".", 1)
    size = int(size)
    out = bytearray(size)
    bit = 0
    for ch in data:
        v = T.index(ch)
        for k in range(6):
            if v >> k & 1 and bit // 8 < size:
                out[bit // 8] |= 1 << (bit % 8)
            bit += 1
    return bytes(out)


def settings_text(raw):
    """The plugin's own state inside the fxb/fxp chunk, or None for an empty one (a Default preset)."""
    if raw[:4] != b"CcnK":
        raise ValueError("not a VST2 state chunk")
    kind = raw[8:12]
    if kind == b"FBCh":      # bank: 156 bytes of header, then the chunk's size and the chunk
        at = 156
    elif kind == b"FPCh":    # program: 56 bytes of header (with the program name), then the size and the chunk
        at = 56
    else:
        raise ValueError("an fxb/fxp kind this does not read (%r)" % kind)
    n = struct.unpack(">i", raw[at:at + 4])[0]
    text = raw[at + 4:at + 4 + n].rstrip(b"\0")
    return text if text else None


def class_id(vendor, name, uid4, windows):
    """The VST3 build's class ID (wrapper/vst3_wrap.c make_cid): "MPC3", the uid, 8 bytes of FNV-1a over vendor and name;
    as text the way the DAW's platform writes it."""
    h = 1469598103934665603
    for part in (vendor, name):
        for c in part.encode("utf-8"):
            h = ((h ^ c) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    cid = b"MPC3" + uid4 + h.to_bytes(8, "big")
    if windows:   # a GUID: Data1 (32 bits), Data2 and Data3 (16) little-endian, then 8 bytes as they are
        d1, d2, d3 = struct.unpack("<IHH", cid[:8])
        return "%08X%04X%04X" % (d1, d2, d3) + cid[8:].hex().upper()
    return cid.hex().upper()


def vstpreset(cid, comp, meta):
    """Steinberg's preset file: header (VST3, version 1, class ID, the chunk list's offset), the chunks, the list."""
    head = 4 + 4 + 32 + 8
    info = meta.encode("utf-8")
    comp_at, info_at = head, head + len(comp)
    list_at = info_at + len(info)
    out = b"VST3" + struct.pack("<i", 1) + cid.encode("ascii") + struct.pack("<q", list_at)
    out += comp + info
    out += b"List" + struct.pack("<i", 2)
    out += b"Comp" + struct.pack("<qq", comp_at, len(comp))
    out += b"Info" + struct.pack("<qq", info_at, len(info))
    return out


def convert(path, out_dir, windows):
    x = open(path, encoding="utf-8").read()
    plug = re.search(r"<PLUGIN\b([^>]*)>", x, re.S)
    state = re.search(r"<state>(.*?)</state>", x, re.S)
    if not plug or not state:
        return "skipped (not an MPC plugin preset)"
    attr = dict(re.findall(r'(\w+)="([^"]*)"', plug.group(1)))
    name, vendor, uid = attr.get("name", ""), attr.get("manufacturer", ""), attr.get("uid", "")
    if not name or not vendor or not re.fullmatch(r"[0-9a-fA-F]{8}", uid):
        return "skipped (no plugin name, vendor or uid)"
    text = settings_text(b64dec(state.group(1).strip()))
    if text is None:
        return "skipped (an empty preset: the plugin's defaults)"
    pname = os.path.splitext(os.path.basename(path))[0]   # the name it was saved under (<preset> is the plugin's program: "Init")
    comp = b"mpc-vst3 state\n" + text + b"\n\x01program=0\nbypass=0\n"
    meta = ('<?xml version="1.0" encoding="utf-8"?>\n<MetaInfo>\n'
            '\t<Attr id="MediaType" value="VstPreset" type="string" flags="writeProtected"></Attr>\n'
            '\t<Attr id="PlugInName" value=%s type="string" flags="writeProtected"></Attr>\n'
            '\t<Attr id="PlugInCategory" value="%s" type="string" flags="writeProtected"></Attr>\n'
            '\t<Attr id="MediaName" value=%s type="string" flags="writeProtected"></Attr>\n</MetaInfo>\n') % (
        '"%s"' % escape(name, {'"': "&quot;"}), "Instrument" if attr.get("isInstrument") == "1" else "Fx",
        '"%s"' % escape(pname, {'"': "&quot;"}))
    cid = class_id(vendor, name, bytes.fromhex(uid), windows)
    safe = re.sub(r'[\\/:*?"<>|]', "_", pname)
    os.makedirs(out_dir, exist_ok=True)
    dst = os.path.join(out_dir, safe + ".vstpreset")
    open(dst, "wb").write(vstpreset(cid, comp, meta))
    return "-> " + dst


def main(argv):
    windows = sys.platform.startswith("win")
    out_dir, paths, i = None, [], 0
    while i < len(argv):
        a = argv[i]
        if a == "--windows": windows = True
        elif a == "--mac-linux": windows = False
        elif a == "-o" and i + 1 < len(argv): out_dir = argv[i + 1]; i += 1
        elif a in ("-h", "--help"): print(__doc__); return 0
        else: paths.append(a)
        i += 1
    if not paths:
        print(__doc__); return 2
    files = []
    for p in paths:
        if os.path.isdir(p):
            files += sorted(os.path.join(b, f) for b, _, fs in os.walk(p) for f in fs if f.lower().endswith(".xpl"))
        else:
            files.append(p)
    bad = 0
    for f in files:
        try:
            msg = convert(f, out_dir or os.path.dirname(os.path.abspath(f)), windows)
        except Exception as e:  # one bad file never stops the rest
            msg, bad = "FAILED (%s)" % e, bad + 1
        print("%s: %s" % (f, msg))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
