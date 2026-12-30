# 17. Documentation generation

- Order: close the editor → build → `GODOTPP_NONINTERACTIVE=1 python3
  tools/generate_xml_docs.py` → review `git diff doc_classes/` → fill every
  empty `<description>` → build (docs compile into the binary) → regenerate:
  the diff must be empty apart from escaping (`>` becomes `&gt;`).
- The doctool KEEPS descriptions of existing members, ADDS new members with
  empty text, DROPS removed ones and re-sorts alphabetically. Write `<`/`>`
  as `&lt;`/`&gt;`.
- A regeneration with zero diff proves the bound API matches the docs (use
  it after big refactors).
- BBCode: `[Class]`, `[method C.m]`, `[member C.p]`, `[signal C.s]`,
  `[param x]`, `[constant C]`, `[enum C.E]`, `[code]`, `[codeblock]`, `[b]`, `[i]`.
