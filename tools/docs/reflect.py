"""
Reads Unreal reflection markup (UCLASS, USTRUCT, UENUM, UFUNCTION, UPROPERTY, dynamic delegates) and the doc comments
above it from C++ headers. No compiler, no engine: a small scanner that understands balanced brackets, strings and
comments, which is all Unreal's own markup needs.
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from typing import Optional


# ---------------------------------------------------------------------------------------------------------- model --

@dataclass
class Doc:
    text: str = ""
    params: dict[str, str] = field(default_factory=dict)
    returns: str = ""

    def __bool__(self) -> bool:
        return bool(self.text or self.params or self.returns)


@dataclass
class Specifiers:
    """UFUNCTION(BlueprintPure, Category = "A|B", meta = (DefaultToSelf = "Owner")): flags, key/values and meta."""
    flags: set[str] = field(default_factory=set)
    values: dict[str, str] = field(default_factory=dict)
    meta: dict[str, str] = field(default_factory=dict)

    @property
    def category(self) -> str:
        return self.values.get("Category", "")


@dataclass
class Param:
    type: str
    name: str
    default: Optional[str] = None

    @property
    def is_output(self) -> bool:
        """Blueprint treats a non-const reference as an output pin."""
        return self.type.endswith("&") and not self.type.startswith("const ")


@dataclass
class Function:
    name: str
    return_type: str
    params: list[Param]
    doc: Doc
    specifiers: Optional[Specifiers]  # None: plain C++
    is_static: bool = False
    is_const: bool = False

    @property
    def is_pure(self) -> bool:
        return self.specifiers is not None and "BlueprintPure" in self.specifiers.flags

    @property
    def is_blueprint(self) -> bool:
        return self.specifiers is not None and bool({"BlueprintPure", "BlueprintCallable"} & self.specifiers.flags)

    @property
    def display_name(self) -> str:
        if self.specifiers and "DisplayName" in self.specifiers.meta:
            return self.specifiers.meta["DisplayName"]
        return display_name(self.name)

    @property
    def is_deprecated(self) -> bool:
        return self.specifiers is not None and "DeprecatedFunction" in self.specifiers.meta

    def signature(self) -> str:
        params = ", ".join(f"{p.type} {p.name}" + (f" = {p.default}" if p.default else "") for p in self.params)
        prefix = "static " if self.is_static else ""
        suffix = " const" if self.is_const else ""
        return f"{prefix}{self.return_type} {self.name}({params}){suffix}"


@dataclass
class Property:
    name: str
    type: str
    default: Optional[str]
    doc: Doc
    specifiers: Specifiers

    @property
    def display_name(self) -> str:
        if "DisplayName" in self.specifiers.meta:
            return self.specifiers.meta["DisplayName"]
        return display_name(self.name, is_bool=self.type == "bool")

    @property
    def is_config(self) -> bool:
        return "Config" in self.specifiers.flags or "GlobalConfig" in self.specifiers.flags

    @property
    def is_event(self) -> bool:
        return "BlueprintAssignable" in self.specifiers.flags


@dataclass
class EnumValue:
    name: str
    doc: Doc
    display_name: str


@dataclass
class Enum:
    name: str
    doc: Doc
    specifiers: Specifiers
    values: list[EnumValue]


@dataclass
class Delegate:
    name: str
    macro: str
    params: list[Param]
    doc: Doc

    @property
    def is_multicast(self) -> bool:
        return "MULTICAST" in self.macro


@dataclass
class Class:
    """A UCLASS or USTRUCT."""
    name: str
    kind: str  # "class" or "struct"
    base: str
    doc: Doc
    specifiers: Specifiers
    functions: list[Function] = field(default_factory=list)
    properties: list[Property] = field(default_factory=list)
    cpp_functions: list[Function] = field(default_factory=list)

    @property
    def display_name(self) -> str:
        return self.specifiers.meta.get("DisplayName") or self.specifiers.values.get("DisplayName") or display_name(self.name[1:])

    @property
    def is_settings(self) -> bool:
        return self.base == "UDeveloperSettings" or "Config" in self.specifiers.values

    @property
    def config_file(self) -> str:
        return self.specifiers.values.get("Config", "Game")

    @property
    def script_name(self) -> str:
        """The name Unreal registers: the C++ name without its U/A/F prefix."""
        return self.name[1:] if self.name[:1] in "UAF" and self.name[1:2].isupper() else self.name


@dataclass
class Header:
    path: str
    classes: list[Class]
    enums: list[Enum]
    delegates: list[Delegate]

    def is_empty(self) -> bool:
        return not (self.classes or self.enums or self.delegates)


# ------------------------------------------------------------------------------------------------------- scanning --

_IDENT = re.compile(r"[A-Za-z_]\w*")
_PAIRS = {"(": ")", "{": "}", "[": "]", "<": ">"}


def strip_line_comments(text: str) -> str:
    """Blanks // comments and preprocessor lines (same length, so offsets stay valid). Block comments are kept."""
    out = []
    i = 0
    n = len(text)
    line_start = True
    while i < n:
        c = text[i]
        if c == '"':
            j = _skip_string(text, i)
            out.append(text[i:j])
            i = j
            line_start = False
            continue
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(text[i:j])
            i = j
            line_start = False
            continue
        if text.startswith("//", i) or (line_start and c == "#"):
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
            continue
        if c == "\n":
            line_start = True
        elif not c.isspace():
            line_start = False
        out.append(c)
        i += 1
    return "".join(out)


def _skip_string(text: str, i: int) -> int:
    j = i + 1
    while j < len(text):
        if text[j] == "\\":
            j += 2
            continue
        if text[j] == '"':
            return j + 1
        j += 1
    return j


def _skip_block_comment(text: str, i: int) -> int:
    j = text.find("*/", i + 2)
    return len(text) if j < 0 else j + 2


def match_bracket(text: str, i: int, angle: bool = False) -> int:
    """text[i] opens a bracket: returns the index just past its partner. Strings and comments are skipped."""
    opener = text[i]
    stack = [_PAIRS[opener]]
    j = i + 1
    openers = "({[<" if angle else "({["
    while j < len(text) and stack:
        c = text[j]
        if c == '"':
            j = _skip_string(text, j)
            continue
        if text.startswith("/*", j):
            j = _skip_block_comment(text, j)
            continue
        if c in openers:
            stack.append(_PAIRS[c])
        elif c == stack[-1]:
            stack.pop()
        j += 1
    return j


def split_top_level(text: str, sep: str = ",") -> list[str]:
    """Splits on sep outside brackets (template angle brackets included), strings and comments."""
    parts = []
    depth = 0
    start = 0
    i = 0
    while i < len(text):
        c = text[i]
        if c == '"':
            i = _skip_string(text, i)
            continue
        if text.startswith("/*", i):
            i = _skip_block_comment(text, i)
            continue
        if c in "({[<":
            depth += 1
        elif c in ")}]>":
            depth -= 1
        elif c == sep and depth == 0:
            parts.append(text[start:i])
            start = i + 1
        i += 1
    parts.append(text[start:])
    return [p.strip() for p in parts if p.strip()]


def find_statement_end(text: str, i: int) -> int:
    """Index of the ';' or '{' that ends the declaration starting at i (outside brackets)."""
    while i < len(text):
        c = text[i]
        if c == '"':
            i = _skip_string(text, i)
            continue
        if text.startswith("/*", i):
            i = _skip_block_comment(text, i)
            continue
        if c in "([":
            i = match_bracket(text, i)
            continue
        if c in ";{":
            return i
        i += 1
    return len(text)


# -------------------------------------------------------------------------------------------------- doc comments --

def doc_before(text: str, pos: int) -> Doc:
    """The block comment that ends right before pos (only whitespace, or a UDELEGATE(...) between)."""
    before = text[:pos].rstrip()
    m = re.search(r"UDELEGATE\s*\([^)]*\)$", before)
    if m:
        before = before[: m.start()].rstrip()
    if not before.endswith("*/"):
        return Doc()
    start = before.rfind("/*")
    if start < 0:
        return Doc()
    return parse_doc(before[start:])


def parse_doc(comment: str) -> Doc:
    body = comment.strip()
    body = re.sub(r"^/\*+", "", body)
    body = re.sub(r"\*+/$", "", body)
    lines = []
    params: dict[str, str] = {}
    returns = ""
    for raw in body.splitlines():
        line = re.sub(r"^\s*\*?\s?", "", raw).rstrip()
        tag = re.match(r"@(param|return|returns)\b\s*(.*)", line.strip())
        if tag:
            if tag.group(1) == "param":
                name, _, rest = tag.group(2).partition(" ")
                params[name] = rest.strip()
            else:
                returns = tag.group(2).strip()
            continue
        lines.append(line)
    return Doc(_to_markdown(lines), params, returns)


def _to_markdown(lines: list[str]) -> str:
    """Comment lines to Markdown: lists get the blank line Markdown needs; prose lines are joined."""
    out: list[str] = []
    for line in lines:
        stripped = line.strip()
        is_item = bool(re.match(r"([-*]|\d+[.)])\s", stripped))
        if not stripped:
            out.append("")
        elif is_item:
            if out and out[-1] and not _is_item(out[-1]) and not out[-1].startswith("  "):
                out.append("")
            out.append(stripped)
        elif out and out[-1] and (line.startswith("  ") and _is_item_block(out)):
            out[-1] += " " + stripped  # continuation of a list item
        elif out and out[-1] and not _is_item(out[-1]):
            out[-1] += " " + stripped
        elif out and out[-1] and _is_item(out[-1]):
            out[-1] += " " + stripped
        else:
            out.append(stripped)
    return "\n".join(out).strip()


def _is_item(line: str) -> bool:
    return bool(re.match(r"([-*]|\d+[.)])\s", line))


def _is_item_block(out: list[str]) -> bool:
    return bool(out) and _is_item(out[-1])


# --------------------------------------------------------------------------------------------------- specifiers --

def parse_specifiers(args: str) -> Specifiers:
    spec = Specifiers()
    for part in split_top_level(args):
        key, eq, value = part.partition("=")
        key = key.strip()
        if not eq:
            spec.flags.add(key)
            continue
        value = value.strip()
        if key.lower() == "meta" and value.startswith("("):
            inner = parse_specifiers(value[1:-1])
            spec.meta.update(inner.values)
            spec.meta.update({flag: "" for flag in inner.flags})
        else:
            spec.values[key] = _unquote(value)
    return spec


def _unquote(value: str) -> str:
    value = value.strip()
    if len(value) >= 2 and value[0] == '"' and value[-1] == '"':
        return value[1:-1]
    return value


# ----------------------------------------------------------------------------------------------- declarations --

_DECL_NOISE = {"static", "virtual", "inline", "FORCEINLINE", "explicit", "constexpr", "UE_DEPRECATED"}


def parse_function(decl: str, doc: Doc, specifiers: Optional[Specifiers]) -> Optional[Function]:
    """`static bool Foo(const FKey& Key, int32 N = 0) const` -> Function. None when decl isn't a function."""
    decl = " ".join(decl.split())
    open_paren = decl.find("(")
    if open_paren < 0:
        return None
    close_paren = match_bracket(decl, open_paren) - 1
    head = decl[:open_paren].strip()
    params_text = decl[open_paren + 1 : close_paren]
    tail = decl[close_paren + 1 :].strip()
    names = list(_IDENT.finditer(head))
    if not names:
        return None
    name = names[-1].group(0)
    words = head[: names[-1].start()].split()
    is_static = "static" in words
    return_type = " ".join(w for w in words if w not in _DECL_NOISE)
    if not return_type or name == "operator" or "operator" in head:
        return None  # constructor, destructor or operator
    params = [parse_param(p) for p in split_top_level(params_text)]
    return Function(
        name=name,
        return_type=return_type,
        params=[p for p in params if p],
        doc=doc,
        specifiers=specifiers,
        is_static=is_static,
        is_const=bool(re.match(r"const\b", tail)),
    )


def parse_param(text: str) -> Optional[Param]:
    parts = split_top_level(text, "=")
    decl = parts[0]
    default = "=".join(parts[1:]).strip() or None
    names = list(_IDENT.finditer(decl))
    if not names:
        return None
    if len(names) == 1:  # unnamed parameter, e.g. (bool)
        return Param(type=decl.strip(), name="", default=default)
    name = names[-1].group(0)
    ptype = " ".join(decl[: names[-1].start()].split())
    ptype = re.sub(r"\s+([*&])", r"\1", ptype)
    return Param(type=ptype, name=name, default=default)


def parse_property(decl: str, doc: Doc, specifiers: Specifiers) -> Optional[Property]:
    decl = " ".join(decl.split())
    default = None
    parts = split_top_level(decl, "=")
    if len(parts) > 1:
        decl, default = parts[0], "=".join(parts[1:]).strip()
    brace = decl.find("{")
    if brace >= 0:  # bValue{true}
        default = decl[brace + 1 : decl.rfind("}")].strip()
        decl = decl[:brace].strip()
    names = list(_IDENT.finditer(decl))
    if len(names) < 2:
        return None
    name = names[-1].group(0)
    ptype = re.sub(r"\s+([*&])", r"\1", " ".join(decl[: names[-1].start()].split()))
    return Property(name=name, type=ptype, default=default, doc=doc, specifiers=specifiers)


def parse_delegate(macro: str, args: str, doc: Doc) -> Delegate:
    parts = split_top_level(args)
    returns = "_RetVal" in macro
    if returns:
        parts = parts[1:]
    name = parts[0]
    rest = parts[1:]
    if macro.startswith("DECLARE_DYNAMIC"):
        params = [Param(type=re.sub(r"\s+([*&])", r"\1", rest[i]), name=rest[i + 1]) for i in range(0, len(rest) - 1, 2)]
    else:
        params = [Param(type=t, name="") for t in rest]
    return Delegate(name=name, macro=macro, params=params, doc=doc)


# ------------------------------------------------------------------------------------------------------- bodies --

_ACCESS = re.compile(r"\b(public|private|protected)\s*:(?!:)")
_MEMBER_MACRO = re.compile(r"\b(UFUNCTION|UPROPERTY)\s*\(")


def parse_body(text: str, body_start: int, body_end: int, owner: Class, default_access: str) -> None:
    """Fills owner with the members declared between body_start and body_end (text has // comments blanked)."""
    i = body_start
    access = default_access
    pending_doc_end = -1
    while i < body_end:
        c = text[i]
        if c.isspace():
            i += 1
            continue
        if c == '"':
            i = _skip_string(text, i)
            continue
        if text.startswith("/*", i):
            i = _skip_block_comment(text, i)
            pending_doc_end = i
            continue
        m = _ACCESS.match(text, i)
        if m:
            access = m.group(1)
            i = m.end()
            continue
        m = _MEMBER_MACRO.match(text, i)
        if m:
            args_end = match_bracket(text, m.end() - 1)
            spec = parse_specifiers(text[m.end() : args_end - 1])
            doc = doc_before(text, m.start())
            decl_end = find_statement_end(text, args_end)
            decl = text[args_end:decl_end].strip()
            if access == "private":
                pass  # private reflection (UFUNCTION() for delegates, AllowPrivateAccess) isn't API
            elif m.group(1) == "UFUNCTION":
                fn = parse_function(decl, doc, spec)
                if fn:
                    owner.functions.append(fn)
            else:
                prop = parse_property(decl, doc, spec)
                if prop:
                    owner.properties.append(prop)
            i = _past_statement(text, decl_end)
            continue
        m = re.compile(r"(GENERATED_\w*BODY|UE_DEPRECATED|friend|DECLARE_\w+|using|typedef|enum|struct|class)\b").match(text, i)
        if m and m.group(1).startswith("GENERATED"):
            i = match_bracket(text, text.index("(", m.end()))
            continue
        decl_end = find_statement_end(text, i)
        if access == "public" and not m:
            decl = text[i:decl_end]
            doc = doc_before(text, i) if pending_doc_end >= 0 and not text[pending_doc_end:i].strip() else Doc()
            fn = parse_function(decl, doc, None)
            if fn and doc and not re.search(r"\boverride\b", decl) and fn.name != owner.name:
                owner.cpp_functions.append(fn)
        i = _past_statement(text, decl_end)
        pending_doc_end = -1


def _past_statement(text: str, end: int) -> int:
    """After the ';', or after the {...} body (and an optional ';')."""
    if end >= len(text):
        return end
    if text[end] == "{":
        end = match_bracket(text, end)
        rest = text[end:].lstrip()
        if rest.startswith(";"):
            end = len(text) - len(rest) + 1
        return end
    return end + 1


# -------------------------------------------------------------------------------------------------------- header --

_TYPE_MACRO = re.compile(r"\b(UCLASS|USTRUCT|UENUM)\s*\(")
_DELEGATE_MACRO = re.compile(r"\b(DECLARE_DYNAMIC(?:_MULTICAST)?_DELEGATE\w*)\s*\(")
_TYPE_HEAD = re.compile(r"\s*(enum\s+class|enum|class|struct)\s+(?:\w+_API\s+)?(\w+)\s*(?::\s*([^{]+?))?\s*\{")


def parse_header(source: str, path: str = "") -> Header:
    text = strip_line_comments(source)
    header = Header(path=path, classes=[], enums=[], delegates=[])

    for m in _DELEGATE_MACRO.finditer(text):
        if _inside_comment(text, m.start()):
            continue
        args_end = match_bracket(text, m.end() - 1)
        header.delegates.append(parse_delegate(m.group(1), text[m.end() : args_end - 1], doc_before(text, m.start())))

    for m in _TYPE_MACRO.finditer(text):
        if _inside_comment(text, m.start()):
            continue
        args_end = match_bracket(text, m.end() - 1)
        spec = parse_specifiers(text[m.end() : args_end - 1])
        doc = doc_before(text, m.start())
        head = _TYPE_HEAD.match(text, args_end)
        if not head:
            continue
        kind, name, base = head.group(1), head.group(2), (head.group(3) or "")
        body_start = head.end()
        body_end = match_bracket(text, body_start - 1) - 1
        base = re.sub(r"^(public|protected|private)\s+", "", base.strip())
        if m.group(1) == "UENUM":
            header.enums.append(Enum(name, doc, spec, parse_enum_values(text[body_start:body_end])))
            continue
        owner = Class(name=name, kind="struct" if kind == "struct" else "class", base=base.split(",")[0].strip(), doc=doc, specifiers=spec)
        parse_body(text, body_start, body_end, owner, "public" if owner.kind == "struct" else "private")
        header.classes.append(owner)
    return header


def _inside_comment(text: str, pos: int) -> bool:
    start = text.rfind("/*", 0, pos)
    return start >= 0 and text.find("*/", start) > pos


def parse_enum_values(body: str) -> list[EnumValue]:
    values = []
    for chunk in split_top_level(body):
        docs = re.findall(r"/\*.*?\*/", chunk, re.S)
        rest = re.sub(r"/\*.*?\*/", "", chunk, flags=re.S).strip()
        m = re.match(r"(\w+)", rest)
        if not m:
            continue
        name = m.group(1)
        meta = re.search(r"UMETA\s*\((.*)\)", rest, re.S)
        shown = parse_specifiers(meta.group(1)).values.get("DisplayName", "") if meta else ""
        values.append(EnumValue(name, parse_doc(docs[-1]) if docs else Doc(), shown or display_name(name)))
    return values


# ------------------------------------------------------------------------------------------------- display names --

def display_name(name: str, is_bool: bool = False) -> str:
    """Approximates FName::NameToDisplayString: SetActionSetOverride -> Set Action Set Override, bReset -> Reset."""
    if is_bool and len(name) > 1 and name[0] == "b" and name[1].isupper():
        name = name[1:]
    out = []
    for i, c in enumerate(name):
        if c == "_":
            out.append(" ")
            continue
        prev = name[i - 1] if i else ""
        nxt = name[i + 1] if i + 1 < len(name) else ""
        if i and c.isupper() and (prev.islower() or (prev.isupper() and nxt.islower())):
            out.append(" ")
        elif i and c.isdigit() and prev.isalpha() and not prev.isupper():
            out.append(" ")
        out.append(c)
    return " ".join("".join(out).split())
