#!/usr/bin/env python3
"""Read package/version metadata out of an APK's binary AndroidManifest.xml.

The manifest is AXML (Android binary XML).  Only the pieces the launcher
needs are decoded: the <manifest> attributes (package, versionCode,
versionName, ...), the permissions and the launcher activity.

Usage:
    python apk_manifest.py <apk> [more.apk ...] [--json out.json]
"""
import argparse
import json
import os
import struct
import zipfile

# AXML chunk headers are {uint16 type, uint16 headerSize, uint32 size}.
CHUNK_STRING_POOL = 0x0001
CHUNK_START_NAMESPACE = 0x0100
CHUNK_END_NAMESPACE = 0x0101
CHUNK_START_ELEMENT = 0x0102
CHUNK_END_ELEMENT = 0x0103
RES_XML_TYPE = 0x0003

TYPE_REFERENCE = 0x01
TYPE_STRING = 0x03
TYPE_INT_DEC = 0x10
TYPE_INT_HEX = 0x11
TYPE_INT_BOOLEAN = 0x12


class AxmlError(Exception):
    pass


def _utf16_len(buf, off):
    """Read the UTF-16 length prefix of a pool string."""
    val = struct.unpack_from("<H", buf, off)[0]
    if val & 0x8000:
        high = struct.unpack_from("<H", buf, off + 2)[0]
        return ((val & 0x7FFF) << 16) | high, off + 4
    return val, off + 2


def _utf8_len(buf, off):
    val = buf[off]
    if val & 0x80:
        return ((val & 0x7F) << 8) | buf[off + 1], off + 2
    return val, off + 1


def parse_string_pool(buf, off):
    """Return (strings, chunk_end_offset)."""
    header_size, chunk_size = struct.unpack_from("<HI", buf, off + 2)
    string_count, style_count, flags, strings_start, styles_start = \
        struct.unpack_from("<IIIII", buf, off + 8)
    is_utf8 = bool(flags & (1 << 8))
    offsets_at = off + header_size
    strings_base = off + strings_start
    strings = []
    for i in range(string_count):
        (so,) = struct.unpack_from("<I", buf, offsets_at + 4 * i)
        p = strings_base + so
        if is_utf8:
            _n, p = _utf8_len(buf, p)
            n, p = _utf8_len(buf, p)
            raw = buf[p:p + n]
            strings.append(raw.decode("utf-8", "replace"))
        else:
            n, p = _utf16_len(buf, p)
            raw = buf[p:p + n * 2]
            strings.append(raw.decode("utf-16-le", "replace"))
    return strings, off + chunk_size


def _typed_value(buf, off, strings):
    """Decode a Res_value (+ raw string index) at off."""
    raw_index, = struct.unpack_from("<i", buf, off)
    data_type = buf[off + 3]
    data, = struct.unpack_from("<I", buf, off + 4)
    if data_type == TYPE_STRING:
        value = strings[data] if data < len(strings) else ""
    elif data_type == TYPE_REFERENCE:
        value = "0x%08x" % data
    elif data_type == TYPE_INT_BOOLEAN:
        value = bool(data)
    elif data_type in (TYPE_INT_DEC, TYPE_INT_HEX):
        value = data if data_type == TYPE_INT_DEC else "0x%x" % data
    else:
        value = data
    return raw_index, value


def parse_manifest(data):
    """Return a dict with the manifest's interesting bits."""
    out = {"package": "", "versionCode": None, "versionName": "",
           "minSdkVersion": None, "targetSdkVersion": None,
           "permissions": [], "activities": [], "launcher_activity": ""}
    if len(data) < 8:
        raise AxmlError("manifest too short")
    magic, = struct.unpack_from("<I", data, 0)
    if magic != CHUNK_STRING_POOL:
        # The file starts with the XML chunk header; the string pool follows.
        pass
    strings = []
    off = 0
    stack = []
    # walk the chunk list
    while off + 8 <= len(data):
        ctype, header_size = struct.unpack_from("<HH", data, off)
        chunk_size, = struct.unpack_from("<I", data, off + 4)
        if chunk_size == 0:
            break
        if ctype == RES_XML_TYPE:
            # The file header is a container: the chunks follow its own
            # header, so advance by header_size and keep walking.
            off += header_size
            continue
        if ctype == CHUNK_STRING_POOL:
            strings, _ = parse_string_pool(data, off)
        elif ctype == CHUNK_START_ELEMENT:
            name_idx, = struct.unpack_from("<I", data, off + 20)
            attr_start, attr_size, attr_count = struct.unpack_from(
                "<HHH", data, off + 24)
            attrs = {}
            base = off + 16 + attr_start
            for i in range(attr_count):
                a = base + i * attr_size
                # attribute layout: ns(4) name(4) rawValue(4) typedValue(8)
                aname_idx, = struct.unpack_from("<I", data, a + 4)
                _raw, value = _typed_value(data, a + 12, strings)
                aname = strings[aname_idx] if aname_idx < len(strings) else ""
                attrs[aname] = value
            elem = strings[name_idx] if name_idx < len(strings) else ""
            stack.append((elem, attrs))
            if elem == "manifest":
                out["package"] = attrs.get("package", "")
                out["versionCode"] = attrs.get("versionCode")
                out["versionName"] = attrs.get("versionName", "")
                out["minSdkVersion"] = attrs.get("minSdkVersion")
                out["targetSdkVersion"] = attrs.get("targetSdkVersion")
            elif elem == "uses-permission":
                name = attrs.get("name", "")
                if name:
                    out["permissions"].append(name)
            elif elem == "activity":
                name = attrs.get("name", "")
                if name:
                    out["activities"].append(name)
                    # the MAIN/LAUNCHER filter is a child of this activity
                    out["_activity_stack"] = out.get("_activity_stack", []) + [name]
            elif elem == "intent-filter":
                out["_in_filter"] = True
            elif elem == "action":
                if attrs.get("name") == "android.intent.action.MAIN":
                    out["_main_action"] = True
            elif elem == "category":
                if attrs.get("name") == "android.intent.category.LAUNCHER":
                    out["_launcher_category"] = True
        elif ctype == CHUNK_END_ELEMENT:
            if stack:
                elem, _attrs = stack.pop()
                if elem == "intent-filter":
                    out["_in_filter"] = False
                    # an activity whose filter carried MAIN+LAUNCHER is the
                    # one the launcher has to start
                    if out.pop("_main_action", False) and \
                       out.pop("_launcher_category", False):
                        acts = out.get("_activity_stack") or out["activities"]
                        if acts:
                            out["launcher_activity"] = acts[-1]
                    else:
                        out.pop("_main_action", False)
                        out.pop("_launcher_category", False)
                elif elem == "activity":
                    acts = out.get("_activity_stack") or []
                    if acts:
                        out["_activity_stack"] = acts[:-1]
        off += chunk_size
    return out


def manifest_of_apk(apk):
    with zipfile.ZipFile(apk) as zf:
        data = zf.read("AndroidManifest.xml")
    return parse_manifest(data)


def version_from_code(code):
    """Decode the Minecraft versionCode layout (see MinecraftVersion::init)."""
    if code is None:
        return ""
    try:
        code = int(code)
    except (TypeError, ValueError):
        return ""
    if not (950000000 <= code < 990000000) and \
       not (1950000000 <= code < 1990000000):
        return ""
    parts = code % 10000000
    major = 1
    minor = parts // 100000
    parts %= 100000
    patch = parts // 100
    parts %= 100
    return "%d.%d.%d.%d" % (major, minor, patch, parts)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("apks", nargs="+")
    ap.add_argument("--json", default=None)
    args = ap.parse_args()
    results = []
    for a in args.apks:
        try:
            m = manifest_of_apk(a)
        except Exception as e:      # noqa: BLE001 - report and continue
            print("ERROR %s: %s" % (os.path.basename(a), e))
            continue
        m["apk"] = os.path.basename(a)
        m["decodedVersion"] = version_from_code(m.get("versionCode"))
        results.append(m)
        print("%-34s pkg=%s code=%s name=%r decoded=%s minSdk=%s activities=%d"
              % (m["apk"], m["package"], m["versionCode"], m["versionName"],
                 m["decodedVersion"], m["minSdkVersion"], len(m["activities"])))
    if args.json:
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump(results, f, indent=1, ensure_ascii=False)
        print("wrote", args.json)


if __name__ == "__main__":
    main()
