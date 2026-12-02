"""The real Godot API of your target version, from godot-cpp's own extension_api JSON.

    python setup.py api Node2D                 # header, base classes, methods, properties, signals, enums
    python setup.py api Node2D --filter pos    # only members whose name contains "pos"
    python setup.py api Vector2                # built-in types too (Vector2, String, Array...)
    python setup.py api --search mouse         # every class member, utility function and class named *mouse*
    python setup.py api Node --inherited       # include what Node inherits

Use it before writing a godot-cpp call you are not sure exists: types are shown
the way godot-cpp declares them (float -> double, int -> int64_t, RefCounted
classes -> Ref<T>, other classes -> T *, typed arrays -> TypedArray<T>, enums
-> Class::Enum). The answer comes from the API file the build uses
(tools/config.json godotVersion), so it is never a different Godot version.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from functools import lru_cache
from pathlib import Path
from typing import Any

# Bootstrap so absolute imports work whether run as `python tools/foo.py` or `python -m tools.foo`
if str(Path(__file__).resolve().parent.parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))

ROOT = Path(__file__).resolve().parent.parent
Api = dict[str, Any]


def api_file(version: str, root: Path = ROOT) -> Path:
    """The file godot-cpp builds against for `version` (api_version=4.7 -> extension_api-4-7.json)."""
    folder = root / "godot-cpp" / "gdextension"
    exact = folder / f"extension_api-{version.replace('.', '-')}.json"
    return exact if exact.is_file() else folder / "extension_api.json"


@lru_cache(maxsize=4)
def load_api(path: str) -> Api:
    with open(path, encoding="utf-8") as f:
        data: Api = json.load(f)
    return data


def snake(class_name: str) -> str:
    """godot-cpp's camel_to_snake (binding_generator.py): the header file name of a class."""
    name = re.sub("(.)([A-Z][a-z]+)", r"\1_\2", class_name)
    name = re.sub("([a-z0-9])([A-Z])", r"\1_\2", name)
    return name.replace("2_D", "2D").replace("3_D", "3D").lower()


# godot-cpp renames these engine classes (binding_generator.py CLASS_ALIASES).
CLASS_ALIASES = {"ClassDB": "ClassDBSingleton"}


def header_of(class_name: str) -> str:
    """The godot-cpp include of an engine class."""
    return f"<godot_cpp/classes/{snake(CLASS_ALIASES.get(class_name, class_name))}.hpp>"


class Lookup:
    def __init__(self, api: Api) -> None:
        self.api = api
        self.classes: dict[str, Api] = {c["name"]: c for c in api["classes"]}
        self.builtins: dict[str, Api] = {c["name"]: c for c in api["builtin_classes"]}

    def is_refcounted(self, name: str) -> bool:
        cls = self.classes.get(name)
        return bool(cls and cls.get("is_refcounted"))

    def cpp_type(self, type_name: str, meta: str | None = None) -> str:
        if meta in ("int8", "int16", "int32", "int64", "uint8", "uint16", "uint32", "uint64", "char16", "char32"):
            return f"{meta}_t"
        if meta in ("float", "double"):
            return meta
        simple = {"float": "double", "int": "int64_t", "Nil": "Variant"}
        if type_name in simple:
            return simple[type_name]
        if type_name.startswith("typedarray::"):
            inner = type_name.split("::", 1)[1]
            return f"TypedArray<{f'Ref<{inner}>' if self.is_refcounted(inner) else inner}>"
        if type_name.startswith("typeddictionary::"):
            key, value = type_name.split("::", 1)[1].split(";")
            wrap = [f"Ref<{t}>" if self.is_refcounted(t) else t for t in (key, value)]
            return f"TypedDictionary<{wrap[0]}, {wrap[1]}>"
        for prefix, template in (("enum::", "{}"), ("bitfield::", "BitField<{}>")):
            if type_name.startswith(prefix):
                name = type_name[len(prefix) :]
                if name.startswith("GlobalConstants."):
                    name = name.split(".", 1)[1]
                return template.format(name.replace(".", "::"))
        if self.is_refcounted(type_name):
            return f"Ref<{type_name}>"
        if type_name == "Object" or type_name in self.classes:
            return f"{type_name} *"
        return type_name

    def method_line(self, m: Api, builtin: bool = False, owner: str = "") -> str:
        if owner == "Node" and m["name"] == "get_node":
            # godot-cpp (use_template_get_node, the default) declares a template instead.
            return (
                "  template <typename T> T *get_node(NodePath path) const"
                '   // e.g. get_node<Sprite2D>("Sprite"); untyped: get_node_internal(path)'
            )
        args = []
        for a in m.get("arguments", []):
            text = f"{self.cpp_type(a['type'], a.get('meta'))} {a['name']}"
            if "default_value" in a:
                text += f" = {a['default_value']}"
            args.append(text)
        if m.get("is_vararg"):
            args.append("...")
        if builtin:
            ret = self.cpp_type(m.get("return_type", "void")) if m.get("return_type") else "void"
        else:
            rv = m.get("return_value")
            ret = self.cpp_type(rv["type"], rv.get("meta")) if rv else "void"
        flags = [f for f, key in (("static", "is_static"), ("virtual", "is_virtual")) if m.get(key)]
        const = " const" if m.get("is_const") else ""
        prefix = " ".join(flags) + " " if flags else ""
        return f"  {prefix}{ret} {m['name']}({', '.join(args)}){const}"

    def signal_args(self, signal: Api) -> str:
        return ", ".join(f"{self.cpp_type(a['type'])} {a['name']}" for a in signal.get("arguments", []))

    def chain(self, name: str) -> list[str]:
        out: list[str] = []
        while name in self.classes:
            out.append(name)
            name = self.classes[name].get("inherits", "")
        return out

    def describe(self, name: str, needle: str = "", inherited: bool = False) -> str:
        def keep(member: str) -> bool:
            return needle.lower() in member.lower()

        if name in self.builtins:
            b = self.builtins[name]
            lines = [f"{name} (built-in type, #include <godot_cpp/variant/{snake(name)}.hpp>)"]
            members = [f"  {self.cpp_type(m['type'])} {m['name']}" for m in b.get("members", []) if keep(m["name"])]
            methods = [self.method_line(m, builtin=True) for m in b.get("methods", []) if keep(m["name"])]
            for title, items in (("Members", members), ("Methods", methods)):
                if items:
                    lines += [f"\n{title}:"] + items
            return "\n".join(lines)
        if name not in self.classes:
            close = [c for c in list(self.classes) + list(self.builtins) if name.lower() in c.lower()][:12]
            hint = f" Did you mean: {', '.join(close)}?" if close else ""
            return f"No class or built-in type named '{name}' in this Godot API.{hint}"
        chain = self.chain(name)
        c = self.classes[name]
        traits = ["RefCounted: hold it in Ref<>" if c.get("is_refcounted") else "Object: a pointer"]
        if not c.get("is_instantiable", True):
            traits.append("not instantiable (abstract or a singleton)")
        if any(s["name"] == name for s in self.api.get("singletons", [])):
            traits.append(f"singleton: {name}::get_singleton()")
        lines = [
            f"{name}  #include {header_of(name)}"
            + (f"  (C++ name: {CLASS_ALIASES[name]})" if name in CLASS_ALIASES else ""),
            f"  inherits: {' > '.join(chain[1:]) or '-'}",
            f"  {'; '.join(traits)}",
        ]
        for cls_name in chain if inherited else chain[:1]:
            cls = self.classes[cls_name]
            origin = "" if cls_name == name else f" (from {cls_name})"
            sections = {
                "Methods": [self.method_line(m, owner=cls_name) for m in cls.get("methods", []) if keep(m["name"])],
                "Properties": [
                    f"  {self.cpp_type(p['type'].split(',')[0])} {p['name']}  (get: {p.get('getter', '-')}, "
                    f"set: {p.get('setter', '-')})"
                    for p in cls.get("properties", [])
                    if keep(p["name"])
                ],
                "Signals": [f"  {s['name']}({self.signal_args(s)})" for s in cls.get("signals", []) if keep(s["name"])],
                "Enums": [
                    f"  {cls_name}::{e['name']}: " + ", ".join(v["name"] for v in e["values"])
                    for e in cls.get("enums", [])
                    if keep(e["name"]) or any(keep(v["name"]) for v in e["values"])
                ],
                "Constants": [f"  {k['name']} = {k['value']}" for k in cls.get("constants", []) if keep(k["name"])],
            }
            for title, items in sections.items():
                if items:
                    lines += [f"\n{title}{origin}:"] + items
        if not inherited and len(chain) > 1:
            lines.append(f"\n(--inherited adds what {name} inherits from {chain[1]} and above)")
        return "\n".join(lines)

    def search(self, needle: str) -> str:
        low = needle.lower()
        hits: list[str] = [f"class {c}" for c in self.classes if low in c.lower()]
        hits += [f"built-in {c}" for c in self.builtins if low in c.lower()]
        for c in self.classes.values():
            for kind, key in (("method", "methods"), ("property", "properties"), ("signal", "signals")):
                hits += [f"{kind} {c['name']}.{m['name']}" for m in c.get(key, []) if low in m["name"].lower()]
        for b in self.builtins.values():
            hits += [f"method {b['name']}.{m['name']}" for m in b.get("methods", []) if low in m["name"].lower()]
        hits += [
            f"utility UtilityFunctions::{f['name']}" for f in self.api["utility_functions"] if low in f["name"].lower()
        ]
        return "\n".join(hits) if hits else f"Nothing in this Godot API contains '{needle}'."


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="python setup.py api", description=(__doc__ or "").split("\n\n")[0])
    ap.add_argument("name", nargs="?", help="a class or built-in type, e.g. Node2D, Vector2")
    ap.add_argument("--filter", default="", help="only members whose name contains this text")
    ap.add_argument("--inherited", action="store_true", help="include inherited members")
    ap.add_argument("--search", help="search every class, member and utility function by name")
    ap.add_argument("--version", help="Godot API version (default: tools/config.json godotVersion)")
    args = ap.parse_args(sys.argv[1:] if argv is None else argv)
    if not args.name and not args.search:
        ap.print_help()
        return 2
    if args.version:
        version = args.version
    else:
        from tools.config_manager import config

        version = config.getGodotVersion()
    path = api_file(version)
    if not path.is_file():
        print(f"No API file for Godot {version} ({path}). Run: git submodule update --init --recursive")
        return 1
    lookup = Lookup(load_api(str(path)))
    print(f"Godot {version} API ({path.name})\n")
    if args.search:
        print(lookup.search(args.search))
        return 0
    text = lookup.describe(args.name, args.filter, args.inherited)
    print(text)
    return 1 if text.startswith("No class") else 0


if __name__ == "__main__":
    sys.exit(main())
