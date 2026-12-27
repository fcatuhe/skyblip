#!/usr/bin/env python3
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REGISTRY = ROOT / "schemas" / "link.v1.json"
FIRMWARE_HEADER = "firmware/core/comms/link_registry.h"
NAMES_HEADER = "firmware/simulator/world/link_names.h"
MIRRORS_TEST = "firmware/test/core/test_link_mirrors.cpp"
JAVASCRIPT_MODULE = "server/app/javascript/skyblip/link_registry.js"

COMMAND_KEY = {"name": "command", "number": 0, "type": "enum", "enum": "command"}
TYPES = ("unsigned", "integer", "boolean", "text", "bytes", "unsigned_array", "enum")
ENDPOINTS = ("config", "log", "peer")
SENDERS = ("host", "unit", "both")
UNSIGNED_BITS = 32
CLANG_FORMAT_OFF = "// clang-format off"
CPP_TYPES = {"unsigned": "Unsigned", "integer": "Integer", "boolean": "Boolean", "text": "Text",
             "bytes": "Bytes", "unsigned_array": "UnsignedArray", "enum": "Enum"}


def load(path=REGISTRY):
    with open(path, encoding="utf-8") as source:
        return normalised(json.load(source))


def normalised(registry):
    frames = registry["frames"]
    enums = dict(registry["enums"])
    refuse_duplicates("command", [frame["command"] for frame in frames])
    refuse_duplicates("command code", [frame["code"] for frame in frames])
    by_name = {frame["command"]: frame for frame in frames}
    resolved = []
    for frame in frames:
        if frame["endpoint"] not in ENDPOINTS or frame["sender"] not in SENDERS:
            raise ValueError("%s: endpoint or sender is not one of %s, %s"
                             % (frame["command"], ENDPOINTS, SENDERS))
        owner = by_name[frame["keys_of"]] if "keys_of" in frame else frame
        if "keys_of" in owner and owner is not frame:
            raise ValueError("%s: keys_of names %s, which shares a table itself"
                             % (frame["command"], owner["command"]))
        keys = [COMMAND_KEY] + owner["keys"]
        check_keys(frame["command"], keys, enums)
        entry = {"command": frame["command"], "code": frame["code"], "endpoint": frame["endpoint"],
                 "sender": frame["sender"], "keys": keys}
        if "keys_of" in frame:
            entry["keys_of"] = frame["keys_of"]
        resolved.append(entry)
    enums["command"] = {"values": [{"name": frame["command"], "code": frame["code"]}
                                   for frame in frames]}
    for name, enum in enums.items():
        refuse_duplicates("%s value" % name, [value["name"] for value in enum["values"]])
        refuse_duplicates("%s code" % name, [value["code"] for value in enum["values"]])
    return {"title": registry["title"],
            "frames": resolved, "enums": enums}


def check_keys(command, keys, enums):
    refuse_duplicates("%s key" % command, [key["name"] for key in keys])
    numbers = [key["number"] for key in keys]
    if numbers != sorted(set(numbers)):
        raise ValueError("%s: key numbers %s are not unique and ascending" % (command, numbers))
    for key in keys:
        if key["type"] not in TYPES:
            raise ValueError("%s.%s: type %s is not one of %s"
                             % (command, key["name"], key["type"], TYPES))
        if key["type"] == "enum" and key["enum"] != "command" and key["enum"] not in enums:
            raise ValueError("%s.%s: no enum %s" % (command, key["name"], key["enum"]))
        if "bits" in key:
            check_bits(command, key, enums)


def check_bits(command, key, enums):
    if key["type"] != "unsigned" or key["bits"] not in enums:
        raise ValueError("%s.%s: bits name an enum, on an unsigned key" % (command, key["name"]))
    if max(value["code"] for value in enums[key["bits"]]["values"]) >= UNSIGNED_BITS:
        raise ValueError("%s.%s: a bit is numbered under %d"
                         % (command, key["name"], UNSIGNED_BITS))


def refuse_duplicates(what, items):
    seen = set()
    for item in items:
        if item in seen:
            raise ValueError("%s %r appears twice" % (what, item))
        seen.add(item)


def pascal(name):
    return "".join(part.capitalize() for part in name.split("_"))


def constant(name):
    return "k" + pascal(name)


def generated(registry):
    return {
        FIRMWARE_HEADER: firmware_header(registry),
        NAMES_HEADER: names_header(registry),
        MIRRORS_TEST: mirrors_test(registry),
        JAVASCRIPT_MODULE: javascript_module(registry),
    }


def firmware_header(registry):
    lines = [CLANG_FORMAT_OFF, "#ifndef SKYBLIP_CORE_COMMS_LINK_REGISTRY_H",
             "#define SKYBLIP_CORE_COMMS_LINK_REGISTRY_H", "", "#include <cstddef>",
             "#include <cstdint>", "",
             "namespace skyblip::link {", "",
             "constexpr uint32_t kCommandKey = %d;" % COMMAND_KEY["number"], ""]
    for name in ["command"] + [name for name, enum in registry["enums"].items()
                               if name != "command" and "mirrors" not in enum]:
        lines += enum_class(pascal(name), registry["enums"][name]["values"])
    for frame in registry["frames"]:
        if "keys_of" in frame or len(frame["keys"]) == 1:
            continue
        lines += ["namespace %s_key {" % frame["command"], "enum : uint32_t {"]
        for key in frame["keys"][1:]:
            lines.append("    %s = %d," % (constant(key["name"]), key["number"]))
        lines += ["};", "}", ""]
        widths = [key for key in frame["keys"] if "bytes" in key]
        if widths:
            lines.append("namespace %s_bytes {" % frame["command"])
            lines += ["constexpr size_t %s = %d;" % (constant(key["name"]), key["bytes"])
                      for key in widths]
            lines += ["}", ""]
        labels = [key for key in frame["keys"] if "signed_over" in key]
        if labels:
            lines.append("namespace %s_signed_over {" % frame["command"])
            lines += ["constexpr char %s[] = \"%s\";" % (constant(key["name"]), key["signed_over"])
                      for key in labels]
            lines += ["}", ""]
    for frame in registry["frames"]:
        if "keys_of" in frame:
            lines += ["namespace %s_key = %s_key;" % (frame["command"], frame["keys_of"]), ""]
    lines += host_keys(registry["frames"])
    lines += product_key_masks(registry["frames"])
    lines += ["}", "", "#endif"]
    return "\n".join(lines) + "\n"


def product_key_masks(frames):
    lines = []
    for frame in frames:
        if "keys_of" in frame:
            continue
        by_product = {}
        for key in frame["keys"]:
            product = key.get("product")
            if product:
                by_product[product] = by_product.get(product, 0) | (1 << key["number"])
        for product, bits in sorted(by_product.items()):
            lines.append("constexpr uint64_t k%s%sKeys = 0x%X;" % (
                pascal(product), pascal(frame["command"]), bits))
    return lines + [""] if lines else []


def host_keys(frames):
    commands_by_bits = {}
    for frame in frames:
        numbers = [key["number"] for key in frame["keys"]] if frame["sender"] == "host" else [0]
        if max(numbers) >= 64:
            raise ValueError("%s: a host frame's keys are numbered under 64" % frame["command"])
        bits = sum(1 << number for number in numbers)
        commands_by_bits.setdefault(bits, []).append(frame["command"])
    lines = ["constexpr uint64_t host_keys(Command command) {", "    switch (command) {"]
    for bits, commands in commands_by_bits.items():
        lines += ["        case Command::%s:" % pascal(command) for command in commands]
        lines.append("            return 0x%X;" % bits)
    return lines + ["    }", "    return 0;", "}", ""]


def enum_class(name, values):
    lines = ["enum class %s : uint8_t {" % name]
    for value in values:
        lines.append("    %s = %d," % (pascal(value["name"]), value["code"]))
    return lines + ["};", ""]


def names_header(registry):
    lines = [CLANG_FORMAT_OFF, "#ifndef SKYBLIP_SIMULATOR_WORLD_LINK_NAMES_H",
             "#define SKYBLIP_SIMULATOR_WORLD_LINK_NAMES_H", "", "#include <cstdint>", "",
             "#include \"core/events/link.h\"", "", "namespace skyblip::simulator::link_names {", "",
             "enum class Type : uint8_t { %s };" % ", ".join(CPP_TYPES[kind] for kind in TYPES), "",
             "enum class Sender : uint8_t { %s };" % ", ".join(pascal(sender) for sender in SENDERS),
             "",
             "struct Value {", "    const char* name;", "    uint32_t code;", "};", "",
             "struct Enumeration {", "    const Value* values;", "    int count;", "};", "",
             "struct Key {", "    const char* name;", "    uint32_t number;", "    Type type;",
             "    const Enumeration* enumeration;", "    int bytes;", "    bool required;",
             "    const char* product;", "};", "",
             "struct Frame {", "    const char* command;", "    uint32_t code;",
             "    events::Endpoint endpoint;", "    Sender sender;", "    const Key* keys;",
             "    int count;", "};", ""]
    for name, enum in registry["enums"].items():
        lines.append("inline constexpr Value k%sValues[] = {" % pascal(name))
        for value in enum["values"]:
            lines.append("    {\"%s\", %d}," % (value["name"], value["code"]))
        lines += ["};", "inline constexpr Enumeration k%s{k%sValues, %d};"
                  % (pascal(name), pascal(name), len(enum["values"])), ""]
    for frame in registry["frames"]:
        if "keys_of" in frame:
            continue
        lines.append("inline constexpr Key k%sKeys[] = {" % pascal(frame["command"]))
        for key in frame["keys"]:
            enumeration = "&k%s" % pascal(key["enum"]) if key["type"] == "enum" else "nullptr"
            product = "\"%s\"" % key["product"] if key.get("product") else "nullptr"
            lines.append("    {\"%s\", %d, Type::%s, %s, %d, %s, %s}," % (
                key["name"], key["number"], CPP_TYPES[key["type"]], enumeration,
                key.get("bytes", 0), "true" if key.get("required") else "false", product))
        lines += ["};", ""]
    lines.append("inline constexpr Frame kFrames[] = {")
    for frame in registry["frames"]:
        table = pascal(frame.get("keys_of", frame["command"]))
        lines.append("    {\"%s\", %d, events::Endpoint::%s, Sender::%s, k%sKeys, %d}," % (
            frame["command"], frame["code"], pascal(frame["endpoint"]), pascal(frame["sender"]),
            table, len(frame["keys"])))
    lines += ["};", "", "}", "", "#endif"]
    return "\n".join(lines) + "\n"


def mirrors_test(registry):
    mirrored = {name: enum for name, enum in registry["enums"].items() if "mirrors" in enum}
    headers = sorted({enum["mirrors"]["header"] for enum in mirrored.values()})
    lines = [CLANG_FORMAT_OFF, "#include <cstdint>", ""]
    lines += ["#include \"%s\"" % header for header in headers]
    lines += ["", "#pragma GCC diagnostic error \"-Wswitch\"", "", "namespace skyblip {",
              "namespace {", "", "template <class Enumeration>",
              "constexpr uint32_t code(Enumeration value) {",
              "    return static_cast<uint32_t>(value);", "}", ""]
    for enum in mirrored.values():
        lines += exhaustive_switch(enum)
    for name, enum in mirrored.items():
        cpp = enum["mirrors"]["type"]
        for value in enum["values"]:
            lines.append("static_assert(code(%s::%s) == %d, \"%s %s\");" % (
                cpp, value["mirrors"], value["code"], name, value["name"]))
        lines += ["static_assert(on_the_wire(%s::%s), \"%s\");" % (
            cpp, enum["values"][0]["mirrors"], name), ""]
    lines += ["}", "}"]
    return "\n".join(lines) + "\n"


def exhaustive_switch(enum):
    cpp = enum["mirrors"]["type"]
    lines = ["constexpr bool on_the_wire(%s value) {" % cpp, "    switch (value) {"]
    lines += ["        case %s::%s:" % (cpp, value["mirrors"]) for value in enum["values"]]
    lines.append("            return true;")
    off = enum["mirrors"].get("off_the_wire", [])
    lines += ["        case %s::%s:" % (cpp, enumerator) for enumerator in off]
    if off:
        lines.append("            return false;")
    return lines + ["    }", "    return false;", "}", ""]


def javascript_module(registry):
    body = json.dumps(registry, indent=2, ensure_ascii=False)
    return "export const LINK_REGISTRY = Object.freeze(%s);\n" % body



def stale(expected, read):
    return [relative for relative, text in expected.items() if read(relative) != text]


def committed(relative):
    path = ROOT / relative
    return path.read_text(encoding="utf-8") if path.exists() else None


def main():
    return write(generated(load()))


def write(files):
    for relative, text in files.items():
        path = ROOT / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
        print("wrote %s" % relative)
    return 0


if __name__ == "__main__":
    sys.exit(main())
