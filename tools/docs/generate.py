"""
Generates the API reference of an Unreal plugin from its public headers: one Markdown page per header (classes,
Blueprint nodes drawn with klee.js, events, properties, settings with a DefaultGame.ini example, delegates, enums,
structs and the C++-only API), plus the mkdocs.yml with those pages in the navigation.

    python generate.py --headers <Public dir> --site <mkdocs project dir> --module <Module> [--strict]

--strict fails (exit code 1) when a Blueprint function, event, struct, enum or class has no doc comment.
"""

from __future__ import annotations

import argparse
import html
import os
import re
import sys
from collections import OrderedDict

from klee import serialize_function
from reflect import Class, Delegate, Enum, Function, Header, Param, Property, display_name, parse_header

API_DIR = "api"
NAV_PLACEHOLDER = "API reference"

SUBSYSTEM_GETTERS = {
    "UEngineSubsystem": ("Get Engine Subsystem", "GEngine->GetEngineSubsystem<{name}>()"),
    "UGameInstanceSubsystem": ("Get Game Instance Subsystem", "GameInstance->GetSubsystem<{name}>()"),
    "UWorldSubsystem": ("Get World Subsystem", "World->GetSubsystem<{name}>()"),
    "ULocalPlayerSubsystem": ("Get Local Player Subsystem", "LocalPlayer->GetSubsystem<{name}>()"),
}


# ---------------------------------------------------------------------------------------------------- reading --

def read_headers(directory: str, excluded: set[str]) -> list[Header]:
    headers = []
    for root, _, files in os.walk(directory):
        for file in sorted(files):
            if not file.endswith(".h") or file in excluded:
                continue
            path = os.path.join(root, file)
            with open(path, encoding="utf-8") as f:
                header = parse_header(f.read(), path)
            if not header.is_empty():
                headers.append(header)
    return sorted(headers, key=lambda h: os.path.basename(h.path))


def page_name(header: Header) -> str:
    return os.path.basename(header.path)[:-2]


def build_index(headers: list[Header]) -> dict[str, str]:
    """Type name -> link to its section, for cross-references in signatures and tables."""
    links: dict[str, str] = {}
    for header in headers:
        page = f"{page_name(header)}.md"
        for item in [*header.classes, *header.enums, *header.delegates]:
            links[item.name] = f"{page}#{anchor(item.name)}"
    return links


def anchor(name: str) -> str:
    return name.lower()


# ---------------------------------------------------------------------------------------------------- linting --

def missing_docs(headers: list[Header]) -> list[str]:
    problems = []
    for header in headers:
        where = os.path.basename(header.path)
        for cls in header.classes:
            if not cls.doc:
                problems.append(f"{where}: {cls.kind} {cls.name}")
            for fn in cls.functions:
                if fn.is_blueprint and not fn.doc:
                    problems.append(f"{where}: {cls.name}::{fn.name}")
            for prop in cls.properties:
                if (prop.is_event or prop.is_config or cls.kind == "struct") and not prop.doc:
                    problems.append(f"{where}: {cls.name}::{prop.name}")
        for enum in header.enums:
            if not enum.doc:
                problems.append(f"{where}: enum {enum.name}")
    return problems


# ---------------------------------------------------------------------------------------------------- writing --

class Page:
    def __init__(self, links: dict[str, str], module: str, current: str):
        self.lines: list[str] = []
        self.links = links
        self.module = module
        self.current = current

    def add(self, *lines: str) -> None:
        self.lines.extend(lines)

    def text(self) -> str:
        return "\n".join(self.lines).rstrip() + "\n"

    def link_types(self, cpp_type: str) -> str:
        """`TArray<FSteamControllerInfo>` with the plugin's own types linked (inside an HTML code span)."""
        def repl(m: re.Match) -> str:
            name = m.group(0)
            target = self.links.get(name)
            if not target:
                return name
            if target.startswith(f"{self.current}.md#"):
                target = target[len(self.current) + 3:]
            return f'<a href="{target_href(target)}">{name}</a>'
        return re.sub(r"\b[UAFE][A-Z]\w+", repl, html.escape(cpp_type, quote=False))

    def code(self, cpp_type: str) -> str:
        return f"<code>{self.link_types(cpp_type)}</code>"

    def doc(self, text: str) -> str:
        """Doc comment text as Markdown: <Tags> shown literally, the plugin's types linked (code spans kept)."""
        parts = re.split(r"(`[^`]*`)", text)
        for i in range(0, len(parts), 2):
            segment = parts[i].replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
            parts[i] = re.sub(r"\b([UAFE][A-Z]\w+)((?:::\w+)?)", self._doc_link, segment)
        return "".join(parts)

    def _doc_link(self, m: re.Match) -> str:
        target = self.links.get(m.group(1))
        if not target:
            return m.group(0)
        if target.startswith(f"{self.current}.md#"):
            target = target[len(self.current) + 3:]
        return f"[`{m.group(0)}`]({target})"

    def cell(self, text: str) -> str:
        return one_line(self.doc(text))


def target_href(target: str) -> str:
    """mkdocs turns foo.md into foo/ (directory URLs); a raw <a> must point at the built URL."""
    page, _, frag = target.partition("#")
    if page:
        page = "../" + page[:-3] + "/"
    return page + (f"#{frag}" if frag else "")


def write_header_page(header: Header, links: dict[str, str], module: str) -> str:
    name = page_name(header)
    page = Page(links, module, name)
    page.add(f"# {name}", "", f'`#include "{os.path.basename(header.path)}"`', "")
    for cls in header.classes:
        if cls.kind == "class":
            write_class(page, cls)
    if header.delegates:
        write_delegates(page, header.delegates)
    for enum in header.enums:
        write_enum(page, enum)
    for cls in header.classes:
        if cls.kind == "struct":
            write_struct(page, cls)
    return page.text()


def write_class(page: Page, cls: Class) -> None:
    page.add(f"## {cls.name} {{#{anchor(cls.name)}}}", "")
    facts = [f"Base: `{cls.base}`"] if cls.base else []
    if cls.display_name != display_name(cls.name[1:]):
        facts.append(f"Shown as **{cls.display_name}**")
    if facts:
        page.add(" · ".join(facts), "")
    if cls.doc:
        page.add(page.doc(cls.doc.text), "")
    getter = SUBSYSTEM_GETTERS.get(cls.base)
    if getter:
        page.add(
            f"!!! tip \"Getting it\"",
            f"    Blueprint: **{getter[0]}** → *{display_name(cls.script_name)}*. "
            f"C++: `{getter[1].format(name=cls.name)}`.",
            "",
        )
    if cls.is_settings:
        write_settings(page, cls)
    blueprint_functions = [f for f in cls.functions if f.is_blueprint]
    if blueprint_functions:
        page.add("### Blueprint functions", "")
        for category, functions in group_by_category(blueprint_functions).items():
            if category and len(group_by_category(blueprint_functions)) > 1:
                page.add(f"*{category.replace('|', ' › ')}*", "")
            for fn in functions:
                write_function(page, cls, fn)
    events = [p for p in cls.properties if p.is_event]
    if events:
        write_events(page, cls, events)
    plain = [p for p in cls.properties if not p.is_event and not cls.is_settings]
    if plain:
        page.add("### Properties", "")
        write_property_table(page, plain)
    if cls.cpp_functions:
        page.add("### C++ API", "", "Not exposed to Blueprints.", "")
        for fn in cls.cpp_functions:
            page.add(f"#### {fn.name} {{#{anchor(cls.name)}-{anchor(fn.name)}}}", "", f"<pre><code>{page.link_types(fn.signature())}</code></pre>", "")
            if fn.doc:
                page.add(page.doc(fn.doc.text), "")


def group_by_category(functions: list[Function]) -> "OrderedDict[str, list[Function]]":
    groups: OrderedDict[str, list[Function]] = OrderedDict()
    for fn in functions:
        groups.setdefault(fn.specifiers.category if fn.specifiers else "", []).append(fn)
    return groups


def write_function(page: Page, cls: Class, fn: Function) -> None:
    badges = ["Pure" if fn.is_pure else "Callable"]
    if fn.is_static:
        badges.append("static")
    if fn.is_deprecated:
        badges.append("deprecated")
    page.add(f"#### {fn.display_name} {{#{anchor(fn.name)}}}", "")
    page.add(f"<pre><code>{page.link_types(fn.signature())}</code></pre>", "")
    page.add(" ".join(f"`{b}`" for b in badges), "")
    if fn.is_deprecated and fn.specifiers.meta.get("DeprecationMessage"):
        page.add(f"!!! warning \"Deprecated\"", f"    {fn.specifiers.meta['DeprecationMessage']}", "")
    if fn.doc:
        page.add(page.doc(fn.doc.text), "")
    write_function_details(page, fn)
    rows = max(len([p for p in fn.params if not p.is_output]) + (0 if fn.is_static else 1),
               len([p for p in fn.params if p.is_output]) + (1 if fn.return_type != "void" else 0)) + (0 if fn.is_pure else 1)
    height = 70 + 26 * max(rows, 1)
    page.add(
        '<div class="blueprint">',
        f'    <canvas class="klee" data-klee-paste="false" style="height: {height}px">',
        html.escape(serialize_function(cls, fn, page.module)),
        "    </canvas>",
        "</div>",
        "",
    )


def write_function_details(page: Page, fn: Function) -> None:
    meta = fn.specifiers.meta if fn.specifiers else {}
    inputs = [p for p in fn.params if not p.is_output and p.name and p.name != meta.get("WorldContext")]
    outputs = [p for p in fn.params if p.is_output]
    if not inputs and not outputs and fn.return_type == "void":
        return
    page.add('<div markdown="1">', '<details markdown="1">', "<summary>Inputs and outputs</summary>", "")
    page.add("| Pin | Type | Notes |", "|---|---|---|")
    for p in inputs:
        notes = []
        if p.default is not None:
            notes.append(f"default `{p.default}`")
        if p.name == meta.get("DefaultToSelf"):
            notes.append("defaults to self")
        if p.name in [a.strip() for a in meta.get("AdvancedDisplay", "").split(",")]:
            notes.append("advanced")
        if fn.doc.params.get(p.name):
            notes.append(page.cell(fn.doc.params[p.name]))
        page.add(f"| → {display_name(p.name, is_bool=p.type == 'bool')} | {page.code(p.type)} | {'; '.join(notes)} |")
    for p in outputs:
        page.add(f"| {display_name(p.name)} → | {page.code(p.type.rstrip('&'))} | {fn.doc.params.get(p.name, '')} |")
    if fn.return_type != "void":
        page.add(f"| Return Value → | {page.code(fn.return_type)} | {fn.doc.returns} |")
    page.add("", "</details>", "</div>", "")


def write_events(page: Page, cls: Class, events: list[Property]) -> None:
    page.add("### Events", "", "Bind in Blueprint with **Bind Event to …**, or `AddDynamic` in C++.", "")
    for event in events:
        delegate_link = page.links.get(event.type)
        page.add(f"#### {event.display_name} {{#{anchor(event.name)}}}", "")
        page.add(f"<pre><code>{page.link_types(event.type)} {event.name}</code></pre>", "")
        if event.doc:
            page.add(page.doc(event.doc.text), "")
        if delegate_link:
            page.add(f"Parameters: see [{event.type}]({delegate_link}).", "")


def write_property_table(page: Page, properties: list[Property]) -> None:
    page.add("| Property | Type | Default | Description |", "|---|---|---|---|")
    for prop in properties:
        default = f"`{format_default(prop.default)}`" if prop.default else ""
        page.add(f"| **{prop.display_name}**<br>`{prop.name}` | {page.code(prop.type)} | {default} | {page.cell(prop.doc.text)} |")
    page.add("")


def write_settings(page: Page, cls: Class) -> None:
    config = [p for p in cls.properties if p.is_config]
    if not config:
        return
    page.add(
        "### Settings",
        "",
        f"**Project Settings › Plugins › {cls.display_name}**, saved in `Config/Default{cls.config_file}.ini`.",
        "",
    )
    write_property_table(page, config)
    page.add(f"```ini title=\"Config/Default{cls.config_file}.ini\"", f"[/Script/{page.module}.{cls.script_name}]")
    for prop in config:
        page.add(ini_line(prop))
    page.add("```", "")


def ini_line(prop: Property) -> str:
    if prop.type.startswith(("TArray<", "TSet<")):
        return f"+{prop.name}=(...)"
    if prop.type.startswith("TMap<"):
        return f"; {prop.name}: a map, easiest to edit in Project Settings"
    value = format_default(prop.default) if prop.default else ""
    if prop.type == "bool":
        value = "True" if value == "true" else "False"
    return f"{prop.name}={value}"


def format_default(value: str) -> str:
    value = value.strip()
    m = re.match(r'^TEXT\("(.*)"\)$', value)
    if m:
        return m.group(1)
    return value.split("::")[-1] if "::" in value else value


def one_line(text: str) -> str:
    """Table cells: newlines become <br>, pipes are escaped."""
    return text.replace("|", "\\|").replace("\n\n", "<br><br>").replace("\n", "<br>")


def write_delegates(page: Page, delegates: list[Delegate]) -> None:
    page.add("## Delegates", "")
    for delegate in delegates:
        params = ", ".join(f"{p.type} {p.name}".strip() for p in delegate.params) or "no parameters"
        kind = "multicast (event)" if delegate.is_multicast else "single (Blueprint callback)"
        page.add(f"### {delegate.name} {{#{anchor(delegate.name)}}}", "", f"<pre><code>{page.link_types(params)}</code></pre>", "", f"Dynamic, {kind}.", "")
        if delegate.doc:
            page.add(page.doc(delegate.doc.text), "")


def write_enum(page: Page, enum: Enum) -> None:
    page.add(f"## {enum.name} {{#{anchor(enum.name)}}}", "")
    if enum.doc:
        page.add(page.doc(enum.doc.text), "")
    page.add("| Value | Shown as | Description |", "|---|---|---|")
    for value in enum.values:
        page.add(f"| `{value.name}` | {value.display_name} | {page.cell(value.doc.text)} |")
    page.add("")


def write_struct(page: Page, cls: Class) -> None:
    page.add(f"## {cls.name} {{#{anchor(cls.name)}}}", "")
    if cls.doc:
        page.add(page.doc(cls.doc.text), "")
    if cls.properties:
        write_property_table(page, cls.properties)


def write_api_index(headers: list[Header]) -> str:
    lines = [
        "# API reference",
        "",
        "Generated from the plugin's public headers on every push. Each page shows the Blueprint nodes as they "
        "appear in the editor, the events, the settings and the C++-only API.",
        "",
        "| Page | Contents |",
        "|---|---|",
    ]
    for header in headers:
        names = [c.name for c in header.classes] + [e.name for e in header.enums] + [d.name for d in header.delegates]
        lines.append(f"| [{page_name(header)}]({page_name(header)}.md) | {', '.join(f'`{n}`' for n in names)} |")
    return "\n".join(lines) + "\n"


# ------------------------------------------------------------------------------------------------------- mkdocs --

def write_mkdocs_config(site_dir: str, headers: list[Header]) -> None:
    """mkdocs.base.yml with its `- API reference: ...` nav line replaced by the generated pages.

    Text substitution rather than YAML: the base file keeps its comments and its !!python/name tags (which a safe
    YAML loader refuses)."""
    with open(os.path.join(site_dir, "mkdocs.base.yml"), encoding="utf-8") as f:
        base = f.read()
    m = re.search(rf"^(?P<indent>[ \t]*)- {re.escape(NAV_PLACEHOLDER)}:.*$", base, re.M)
    if not m:
        raise SystemExit(f"mkdocs.base.yml: no '- {NAV_PLACEHOLDER}:' entry in nav")
    indent = m.group("indent")
    entries = [("Overview", f"{API_DIR}/index.md")] + [(page_name(h), f"{API_DIR}/{page_name(h)}.md") for h in headers]
    block = [f"{indent}- {NAV_PLACEHOLDER}:"] + [f"{indent}    - {title}: {path}" for title, path in entries]
    with open(os.path.join(site_dir, "mkdocs.yml"), "w", encoding="utf-8") as f:
        f.write("# Generated by tools/docs/generate.py from mkdocs.base.yml: edit that one.\n")
        f.write(base[: m.start()] + "\n".join(block) + base[m.end():])


def generate(headers_dir: str, site_dir: str, module: str, excluded: set[str], strict: bool) -> int:
    headers = read_headers(headers_dir, excluded)
    problems = missing_docs(headers)
    for problem in problems:
        print(f"{'error' if strict else 'warning'}: no doc comment: {problem}", file=sys.stderr)
    if strict and problems:
        return 1
    links = build_index(headers)
    out_dir = os.path.join(site_dir, "docs", API_DIR)
    os.makedirs(out_dir, exist_ok=True)
    for stale in os.listdir(out_dir):
        if stale.endswith(".md"):
            os.remove(os.path.join(out_dir, stale))
    for header in headers:
        with open(os.path.join(out_dir, f"{page_name(header)}.md"), "w", encoding="utf-8") as f:
            f.write(write_header_page(header, links, module))
    with open(os.path.join(out_dir, "index.md"), "w", encoding="utf-8") as f:
        f.write(write_api_index(headers))
    write_mkdocs_config(site_dir, headers)
    print(f"Generated {len(headers)} API pages in {out_dir}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--headers", required=True, help="the plugin module's Public folder")
    parser.add_argument("--site", required=True, help="the mkdocs project (with mkdocs.base.yml and docs/)")
    parser.add_argument("--module", required=True, help="the UE module name, e.g. SteamInputSimplePlugin")
    parser.add_argument("--exclude", action="append", default=[], help="header file names to skip")
    parser.add_argument("--strict", action="store_true", help="fail on public API without doc comments")
    args = parser.parse_args()
    return generate(args.headers, args.site, args.module, set(args.exclude), args.strict)


if __name__ == "__main__":
    sys.exit(main())
