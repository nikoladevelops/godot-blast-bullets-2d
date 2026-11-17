"""Fills EMPTY descriptions in doc_classes/*.xml from a JSON map (authoring help
after tools/generate_xml_docs.py added new members):
  {"Class": {"brief": "...", "description": "...", "member:name": "...", "method:name": "...",
             "signal:name": "...", "constant:NAME": "..."}}
Only empty <description> / member bodies are filled; existing text is kept.
  python3 tools/showcase/fill_docs.py docs.json"""
import json
import re
import sys
from pathlib import Path

DOCS = Path(__file__).resolve().parent.parent.parent / "doc_classes"


def esc(text):
    return text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def fill(cls, entries):
    path = DOCS / f"{cls}.xml"
    s = path.read_text()
    for key, text in entries.items():
        body = esc(text)
        if key == "brief":
            s, n = re.subn(r"<brief_description>\s*</brief_description>", f"<brief_description>\n\t\t{body}\n\t</brief_description>", s, count=1)
        elif key == "description":
            s, n = re.subn(r"(</brief_description>\s*)<description>\s*</description>", lambda m: f"{m.group(1)}<description>\n\t\t{body}\n\t</description>", s, count=1)
        else:
            kind, name = key.split(":", 1)
            if kind == "member":
                pat = re.compile(r'(<member name="' + re.escape(name) + r'"[^>]*>)\s*(</member>)')
                s, n = pat.subn(lambda m: f"{m.group(1)}\n\t\t\t{body}\n\t\t{m.group(2)}", s, count=1)
            else:
                tag = {"method": "method", "signal": "signal", "constant": "constant"}[kind]
                if tag == "constant":
                    pat = re.compile(r'(<constant name="' + re.escape(name) + r'"[^>]*>)\s*(</constant>)')
                    s, n = pat.subn(lambda m: f"{m.group(1)}\n\t\t\t{body}\n\t\t{m.group(2)}", s, count=1)
                else:
                    pat = re.compile(r'(<' + tag + r' name="' + re.escape(name) + r'"[^>]*>.*?<description>)\s*(</description>)', re.S)
                    s, n = pat.subn(lambda m: f"{m.group(1)}\n\t\t\t\t{body}\n\t\t\t{m.group(2)}", s, count=1)
        if n == 0:
            print(f"{cls}: {key} not found or already described")
    path.write_text(s)


if __name__ == "__main__":
    for cls, entries in json.load(open(sys.argv[1])).items():
        fill(cls, entries)
