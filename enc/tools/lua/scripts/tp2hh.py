#!/usr/bin/env python3
r"""
TP2HH: Convert TreeSpice v4.0 (.tsu/.tsi) files to HTML Help (.hhp/.hhc/.html) projects.

Pure-Python replacement for tp2hh_new.lua + tsi4.lua + cmark_gfm/discount + rex_pcre + lxsh.
Uses vendored Mistune (./vendor/mistune) for GitHub Flavored Markdown and a built-in
lightweight Earendel-themed syntax highlighter for Lua and Python code blocks.

Usage:
    python tp2hh.py <datafile.tsu> <language> <template|-> <codepage> [outdir]
"""

import os
import re
import shutil
import sys
import urllib.parse
from dataclasses import dataclass

# Prefer vendored pure-Python packages in ./vendor next to this script.
_SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
_VENDOR_DIR = os.path.join(_SCRIPT_DIR, "vendor")
if os.path.isdir(_VENDOR_DIR) and _VENDOR_DIR not in sys.path:
    sys.path.insert(0, _VENDOR_DIR)

try:
    import mistune
except ImportError as exc:
    raise SystemExit(
        "ERROR: 'mistune' package not found.\n"
        f"Install it into the local vendor folder with:\n"
        f'    pip install --target "{_VENDOR_DIR}" mistune\n'
    ) from exc


# --- HTML & Encoding Helpers --------------------------------------------------

def html_escape(s: str) -> str:
    return (
        s.replace("&", "&amp;")
         .replace("<", "&lt;")
         .replace(">", "&gt;")
         .replace('"', "&quot;")
    )


def resolve_codepage_encoding(codepage: str) -> str:
    cp = str(codepage).strip().lower()
    if cp in ("utf-8", "utf8", "65001"):
        return "utf-8"
    if cp.isdigit():
        return f"cp{cp}"
    return cp


# --- Built-in Lightweight Syntax Highlighters (Earendel Palette) --------------

_STYLES = {
    "comment":   "color: #558817; font-style: italic;",
    "keyword":   "color: #2239a8; font-weight: bold;",
    "constant":  "color: #a8660d;",
    "number":    "color: #a8660d;",
    "string":    "color: #a31515;",
    "builtin":   "color: #006677;",
    "decorator": "color: #795e26;",
}

_LUA_KEYWORDS = frozenset({
    "and", "break", "do", "else", "elseif", "end", "for", "function",
    "goto", "if", "in", "local", "not", "or", "repeat", "return",
    "then", "until", "while",
})

_LUA_CONSTANTS = frozenset({"true", "false", "nil"})

_LUA_BUILTINS = frozenset({
    "_G", "_VERSION", "assert", "collectgarbage", "dofile", "error",
    "getfenv", "getmetatable", "ipairs", "load", "loadfile", "loadstring",
    "module", "next", "pairs", "pcall", "print", "rawequal", "rawget",
    "rawlen", "rawset", "require", "select", "setfenv", "setmetatable",
    "tonumber", "tostring", "type", "unpack", "xpcall",
    "bit", "bit32", "bit64", "coroutine", "debug", "io", "math", "os",
    "package", "string", "table", "utf8",
})

_PY_KEYWORDS = frozenset({
    "and", "as", "assert", "async", "await", "break", "class", "continue",
    "def", "del", "elif", "else", "except", "finally", "for", "from",
    "global", "if", "import", "in", "is", "lambda", "nonlocal", "not",
    "or", "pass", "raise", "return", "try", "while", "with", "yield",
    "match", "case",
})

_PY_CONSTANTS = frozenset({"True", "False", "None", "Ellipsis", "NotImplemented"})

_PY_BUILTINS = frozenset({
    "abs", "all", "any", "ascii", "bin", "bool", "bytearray", "bytes",
    "callable", "chr", "classmethod", "compile", "complex", "delattr",
    "dict", "dir", "divmod", "enumerate", "eval", "exec", "filter",
    "float", "format", "frozenset", "getattr", "globals", "hasattr",
    "hash", "help", "hex", "id", "input", "int", "isinstance", "issubclass",
    "iter", "len", "list", "locals", "map", "max", "memoryview", "min",
    "next", "object", "oct", "open", "ord", "pow", "print", "property",
    "range", "repr", "reversed", "round", "set", "setattr", "slice",
    "sorted", "staticmethod", "str", "sum", "super", "tuple", "type",
    "vars", "zip", "Exception", "ValueError", "TypeError", "KeyError",
    "IndexError", "OSError", "RuntimeError", "ImportError",
})

_RE_LUA_NUM = re.compile(
    r"0[xX][0-9a-fA-F]+(?:\.[0-9a-fA-F]*)?(?:[pP][+-]?\d+)?"
    r"|(?:\d+\.\d*|\.\d+|\d+)(?:[eE][+-]?\d+)?",
    re.ASCII,
)
_RE_IDENT = re.compile(r"[^\W\d]\w*")
_RE_PY_NUM = re.compile(
    r"0[xX][0-9a-fA-F_]+|0[oO][0-7_]+|0[bB][01_]+"
    r"|(?:\d[\d_]*\.(?:\d[\d_]*)?|\.\d[\d_]*|\d[\d_]*)(?:[eE][+-]?\d[\d_]*)?[jJ]?",
    re.ASCII,
)
_RE_PY_STR_PREFIX = re.compile(r"[rRuUbBfF]{1,2}(?=[\"'])")


def _span(kind: str, text: str) -> str:
    return f'<span style="{_STYLES[kind]}">{html_escape(text)}</span>'


def _match_lua_long_bracket(code: str, pos: int):
    """If code[pos:] starts with [=[...]=], return end index; else None."""
    n = len(code)
    if pos >= n or code[pos] != "[":
        return None
    j = pos + 1
    while j < n and code[j] == "=":
        j += 1
    if j >= n or code[j] != "[":
        return None
    eq_count = j - (pos + 1)
    closing = "]" + ("=" * eq_count) + "]"
    end = code.find(closing, j + 1)
    return (end + len(closing)) if end != -1 else n


def highlight_lua(code: str) -> str:
    """Lex and highlight Lua 5.1-5.4 source code to inline-styled HTML."""
    out = []
    plain = []
    n = len(code)
    i = 0
    prev_sig = ""

    def flush_plain():
        if plain:
            out.append(html_escape("".join(plain)))
            plain.clear()

    while i < n:
        ch = code[i]

        # Comment: --[=[...]=] or --...
        if ch == "-" and i + 1 < n and code[i + 1] == "-":
            flush_plain()
            long_end = _match_lua_long_bracket(code, i + 2)
            if long_end is not None:
                out.append(_span("comment", code[i:long_end]))
                i = long_end
            else:
                nl = code.find("\n", i + 2)
                end = nl if nl != -1 else n
                out.append(_span("comment", code[i:end]))
                i = end
            continue

        # Long bracket string: [=[...]=]
        if ch == "[":
            long_end = _match_lua_long_bracket(code, i)
            if long_end is not None:
                flush_plain()
                out.append(_span("string", code[i:long_end]))
                i = long_end
                prev_sig = ""
                continue

        # Quoted string: "..." or '...'
        if ch in ("'", '"'):
            flush_plain()
            quote = ch
            j = i + 1
            while j < n:
                c = code[j]
                if c == "\\":
                    j += 2
                    continue
                if c == quote:
                    j += 1
                    break
                if c == "\n":
                    break
                j += 1
            out.append(_span("string", code[i:j]))
            i = j
            prev_sig = ""
            continue

        # Number (including leading dot like .5, but not .. or method/field access)
        if ch.isdigit() or (
            ch == "." and i + 1 < n and code[i + 1].isdigit()
            and not (i > 0 and (code[i - 1].isalnum() or code[i - 1] == "_"))
        ):
            m = _RE_LUA_NUM.match(code, i)
            if m:
                flush_plain()
                out.append(_span("number", m.group(0)))
                i = m.end()
                prev_sig = ""
                continue

        # Identifier / Keyword / Constant / Builtin
        if ch.isalpha() or ch == "_":
            m = _RE_IDENT.match(code, i)
            if m:
                word = m.group(0)
                if word in _LUA_KEYWORDS:
                    flush_plain()
                    out.append(_span("keyword", word))
                elif word in _LUA_CONSTANTS:
                    flush_plain()
                    out.append(_span("constant", word))
                elif word in _LUA_BUILTINS and prev_sig not in (".", ":"):
                    flush_plain()
                    out.append(_span("builtin", word))
                else:
                    plain.append(word)
                i = m.end()
                prev_sig = ""
                continue

        plain.append(ch)
        if not ch.isspace():
            prev_sig = ch
        i += 1

    flush_plain()
    return "".join(out)


def highlight_python(code: str) -> str:
    """Lex and highlight Python 3 source code to inline-styled HTML."""
    out = []
    plain = []
    n = len(code)
    i = 0
    prev_sig = ""

    def flush_plain():
        if plain:
            out.append(html_escape("".join(plain)))
            plain.clear()

    while i < n:
        ch = code[i]

        # Comment
        if ch == "#":
            flush_plain()
            nl = code.find("\n", i + 1)
            end = nl if nl != -1 else n
            out.append(_span("comment", code[i:end]))
            i = end
            continue

        # Decorator at start of line
        if ch == "@" and (i == 0 or code[i - 1] in "\n \t"):
            m = re.match(r"@[A-Za-z_][A-Za-z0-9_.]*", code[i:])
            if m:
                flush_plain()
                out.append(_span("decorator", m.group(0)))
                i += m.end()
                prev_sig = ""
                continue

        # String (with optional r/u/b/f prefix, single or triple quoted)
        str_start = i
        prefix_m = _RE_PY_STR_PREFIX.match(code, i) if ch in "rRuUbBfF" else None
        qpos = prefix_m.end() if prefix_m else i
        if qpos < n and code[qpos] in ("'", '"'):
            flush_plain()
            quote = code[qpos]
            triple = code[qpos:qpos + 3] == quote * 3
            delim = quote * 3 if triple else quote
            j = qpos + len(delim)
            while j < n:
                if code[j] == "\\":
                    j += 2
                    continue
                if code.startswith(delim, j):
                    j += len(delim)
                    break
                if not triple and code[j] == "\n":
                    break
                j += 1
            out.append(_span("string", code[str_start:j]))
            i = j
            prev_sig = ""
            continue

        # Number
        if ch.isdigit() or (
            ch == "." and i + 1 < n and code[i + 1].isdigit()
            and not (i > 0 and (code[i - 1].isalnum() or code[i - 1] == "_"))
        ):
            m = _RE_PY_NUM.match(code, i)
            if m:
                flush_plain()
                out.append(_span("number", m.group(0)))
                i = m.end()
                prev_sig = ""
                continue

        # Identifier / Keyword / Constant / Builtin
        if ch.isalpha() or ch == "_":
            m = _RE_IDENT.match(code, i)
            if m:
                word = m.group(0)
                if word in _PY_KEYWORDS:
                    flush_plain()
                    out.append(_span("keyword", word))
                elif word in _PY_CONSTANTS:
                    flush_plain()
                    out.append(_span("constant", word))
                elif word in _PY_BUILTINS and prev_sig != ".":
                    flush_plain()
                    out.append(_span("builtin", word))
                else:
                    plain.append(word)
                i = m.end()
                prev_sig = ""
                continue

        plain.append(ch)
        if not ch.isspace():
            prev_sig = ch
        i += 1

    flush_plain()
    return "".join(out)


# --- Markdown Renderer (Mistune + Built-in Highlighter) -----------------------

class HighlightHTMLRenderer(mistune.HTMLRenderer):
    def block_code(self, code, info=None):
        lang = info.strip().split(None, 1)[0].lower() if (info and info.strip()) else ""
        if lang in ("", "lua"):
            return f'<pre><code class="language-lua">{highlight_lua(code)}</code></pre>\n'
        if lang in ("python", "py"):
            return f'<pre><code class="language-python">{highlight_python(code)}</code></pre>\n'
        return super().block_code(code, info)


_MARKDOWN = mistune.create_markdown(
    renderer=HighlightHTMLRenderer(escape=False),
    plugins=["table", "strikethrough", "task_lists", "url"],
)


def render_markdown(md_text: str) -> str:
    """Render GitHub Flavored Markdown to HTML with Lua/Python syntax highlighting."""
    return _MARKDOWN(md_text)


# --- TreeSpice v4.0 Reader ----------------------------------------------------

@dataclass
class Node:
    level: int
    id: int
    art: int
    name: str


@dataclass
class Article:
    id: int
    datatype: str
    ctime: int
    mtime: int
    name: str
    content: str


_RE_V4_HEAD = re.compile(r"^\s*<TreeSpice\s+version\s+4\.0>")
_RE_V4_NODE = re.compile(r"^\s*node\s+lv=(\d+)\s+id=(\d+)\s+art=(\d+)\s+nm=(.*)")
_RE_V4_ART  = re.compile(r"^\s*article\s+id=(\d+)\s+dt=(\S+)\s+ctime=(\d+)\s+mtime=(\d+)\s+nm=(.*)")


def read_tsi_v4(filename: str, fallback_encoding: str = "cp1252"):
    """Read a <TreeSpice version 4.0> file. Returns (nodes, articles)."""
    try:
        with open(filename, "r", encoding="utf-8-sig", newline="") as fp:
            text = fp.read()
    except UnicodeDecodeError:
        with open(filename, "r", encoding=fallback_encoding, errors="replace", newline="") as fp:
            text = fp.read()

    lines = text.replace("\r\n", "\n").splitlines()
    idx = 0
    while idx < len(lines) and lines[idx] == "":
        idx += 1
    if idx >= len(lines) or not _RE_V4_HEAD.match(lines[idx]):
        raise ValueError(f"{filename}: TreeSpice version 4.0 header not found")
    idx += 1

    nodes = []
    articles = []
    state = "nodes"
    cur_art = None
    cur_lines = []

    for lineno, line in enumerate(lines[idx:], start=idx + 1):
        if line == "":
            continue
        if state == "nodes":
            m = _RE_V4_NODE.match(line)
            if m:
                lv, nid, aid, nm = m.groups()
                nodes.append(Node(level=int(lv), id=int(nid), art=int(aid), name=nm))
                continue
            if _RE_V4_ART.match(line):
                state = "articles"
            else:
                raise ValueError(f"{filename}:{lineno}: invalid node line: {line!r}")

        if state == "articles":
            m = _RE_V4_ART.match(line)
            if m:
                if cur_art is not None:
                    cur_art.content = "\n".join(cur_lines)
                    articles.append(cur_art)
                aid, dtype, ctime, mtime, nm = m.groups()
                cur_art = Article(
                    id=int(aid),
                    datatype=dtype,
                    ctime=int(ctime),
                    mtime=int(mtime),
                    name=nm,
                    content="",
                )
                cur_lines = []
            elif line.startswith("#_"):
                if cur_art is None:
                    raise ValueError(f"{filename}:{lineno}: content line before article header")
                cur_lines.append(line[2:])
            else:
                raise ValueError(f"{filename}:{lineno}: invalid article line: {line!r}")

    if cur_art is not None:
        cur_art.content = "\n".join(cur_lines)
        articles.append(cur_art)

    if not nodes:
        raise ValueError(f"{filename}: no nodes found")
    return nodes, articles


def _read_vtext_file(raw_target: str, base_dir: str, fallback_encoding: str = "cp1252") -> str:
    """Resolve and read a V_Text linked file relative to the .tsu/.tsi directory."""
    target = ""
    for line in raw_target.splitlines():
        s = line.strip()
        if s:
            target = s
            break
    if not target:
        return ""

    if target.lower().startswith("file://"):
        parsed = urllib.parse.urlparse(target)
        path_part = urllib.parse.unquote(parsed.path).lstrip("/")
        if re.match(r"^[A-Za-z][:|]([/\\]|$)", path_part):
            if path_part[1] == "|":
                path_part = path_part[0] + ":" + path_part[2:]
            local_path = os.path.normpath(path_part)
        else:
            local_path = os.path.normpath(os.path.join(base_dir, path_part))
    elif os.path.isabs(target) or re.match(r"^[A-Za-z]:[/\\]", target):
        local_path = os.path.normpath(target)
    else:
        local_path = os.path.normpath(os.path.join(base_dir, target))

    try:
        with open(local_path, "r", encoding="utf-8-sig", newline="") as fp:
            text = fp.read()
    except UnicodeDecodeError:
        with open(local_path, "r", encoding=fallback_encoding, errors="replace", newline="") as fp:
            text = fp.read()

    text = text.replace("\r\n", "\n")
    if local_path.lower().endswith(".md") and not text.startswith("<markdown>\n"):
        text = "<markdown>\n" + text
    return text


# --- Article Processing & Postprocessing --------------------------------------

# Skips existing <a>...</a> links, any HTML tags <...>, and quoted words;
# captures plain identifiers / dotted identifiers for {name}: url substitution.
_RE_LINK2_SEARCH = re.compile(
    r"""
    <a\s.*?</a>        |
    <[^>]+>            |
    &quot;\w+&quot;    |
    "\w+"              |
    (\w+(?:\.\w+)*)
    """,
    re.IGNORECASE | re.VERBOSE | re.DOTALL,
)

_RE_PLAINTEXT_STYLE = re.compile(r"\*\*(.*?)\*\*|\*(.*?)\*|`(\*+)`")
_RE_BACKTICK_LINK   = re.compile(r"`([^`\n]+)`")
_RE_LINK1_DEF       = re.compile(r"^\s*\[([^\]]+)\]\s*:\s*(\S+)")
_RE_LINK2_DEF       = re.compile(r"^\s*\{([^}]+)\}\s*:\s*(\S+)")


def postprocess_article(part1: str, part2, is_markdown: bool, local_links: dict) -> str:
    links = {}
    links2 = {}

    if part2:
        for line in part2.splitlines():
            if not line:
                continue
            m = _RE_LINK1_DEF.match(line) if not is_markdown else None
            if m:
                links[m.group(1)] = m.group(2)
            else:
                m2 = _RE_LINK2_DEF.match(line)
                if m2:
                    links2[m2.group(1).lower()] = m2.group(2)

    if not is_markdown:
        def _repl_backtick(m):
            key = m.group(1)
            url = links.get(key) or local_links.get(key)
            return f'<a href="{url}">{key}</a>' if url else m.group(0)

        part1 = _RE_BACKTICK_LINK.sub(_repl_backtick, part1)

    if links2:
        def _repl_word(m):
            word = m.group(1)
            if word:
                url = links2.get(word.lower())
                if url:
                    return f'<a href="{url}">{word}</a>'
            return m.group(0)

        part1 = _RE_LINK2_SEARCH.sub(_repl_word, part1)

    return part1 if is_markdown else f'\n<pre class="plaintext">{part1}</pre>\n'


def process_article(article: str, local_links: dict):
    """
    Process a single article body.
    Returns (rendered_html, is_ready_html, is_markdown).
    """
    nl = article.find("\n")
    if nl != -1:
        first_line = article[:nl]
        rest_start = nl + 1
    else:
        first_line = article
        rest_start = len(article)

    if first_line == "<!--HTML-->":
        return article, True, False

    is_markdown = (first_line == "<markdown>")

    sep = article.find("@@@")
    if sep != -1:
        part1 = article[:sep]
        part2 = article[sep + 3:]
    else:
        part1 = article
        part2 = None

    if is_markdown:
        md_body = part1[rest_start:] if sep == -1 or sep >= rest_start else ""
        part1 = render_markdown(md_body)
    else:
        part1 = html_escape(part1)

        def _repl_style(m):
            if m.group(1) is not None:
                return f"<strong>{m.group(1)}</strong>"
            if m.group(2) is not None:
                return f"<em>{m.group(2)}</em>"
            return m.group(3)

        part1 = _RE_PLAINTEXT_STYLE.sub(_repl_style, part1)

    return postprocess_article(part1, part2, is_markdown, local_links), False, is_markdown


# --- HTML Help Project (.hhp / .hhc / .htm / <id>.html) Writers ---------------

def write_project_header(fp_out, project_name: str, title: str, default_topic: str, language: str):
    window_name = "MyDefaultWindow"
    fp_out.write("[OPTIONS]\n")
    fp_out.write("Compatibility=1.1 or later\n")
    fp_out.write(f"Compiled file={project_name}.chm\n")
    fp_out.write(f"Contents file={project_name}.hhc\n")
    fp_out.write(f"Default Window={window_name}\n")
    fp_out.write(f"Default topic={default_topic}\n")
    fp_out.write("Display compile progress=No\n")
    fp_out.write("Error log file=Logfile.txt\n")
    fp_out.write("Full-text search=Yes\n")
    fp_out.write(f"Language={language}\n")
    fp_out.write(f"Title={title}\n")
    fp_out.write("\n[WINDOWS]\n")
    fp_out.write(
        f'{window_name}=,"{project_name}.hhc",,,"{default_topic}",,,,,0x23520,,0x301e,,,,,,,,0\n'
    )
    fp_out.write("\n[FILES]\n")


def write_toc_header(fp_out):
    fp_out.write(
        '<!DOCTYPE HTML PUBLIC "-//IETF//DTD HTML//EN">\n'
        "<HTML>\n"
        "<HEAD>\n"
        '<meta name="GENERATOR" content="Microsoft&reg; HTML Help Workshop 4.1">\n'
        "<!-- Sitemap 1.0 -->\n"
        "</HEAD><BODY>\n"
        '<OBJECT type="text/site properties">\n'
        '\t<param name="Auto Generated" value="No">\n'
        "</OBJECT>\n"
    )


def load_template(template_path):
    """
    Load api.tem and return (header_lines, footer_text, uses_windows_codepage),
    or None if template_path is '-'.
    """
    if not template_path or template_path == "-":
        return None
    with open(template_path, "r", encoding="utf-8-sig", newline="") as fp:
        raw = fp.read().replace("\r\n", "\n")

    lines = raw.splitlines(keepends=True)
    header_lines = []
    footer_start = len(lines)
    for idx, line in enumerate(lines):
        if line.startswith("<!--Body-->"):
            footer_start = idx + 1
            break
        header_lines.append(line.rstrip("\n"))
    footer_text = "".join(lines[footer_start:])
    uses_windows_cp = any("windows-%s" in ln.lower() for ln in header_lines)
    return header_lines, footer_text, uses_windows_cp


def write_topic_header(fp_out, title: str, template_parts, codepage: str, is_markdown: bool):
    esc_title = html_escape(title)
    if template_parts is None:
        fp_out.write(
            f"<HTML>\n<HEAD>\n<TITLE>\n{esc_title}\n</TITLE>\n</HEAD>\n<BODY>\n"
            f"<H2>{esc_title}</H2>\n<HR>\n"
        )
        return

    header_lines, _, _ = template_parts
    for line in header_lines:
        if "<!--Title-->" in line:
            fp_out.write(line.replace("<!--Title-->", esc_title) + "\n")
        elif "<!--Style-->" in line:
            if is_markdown:
                fp_out.write('<meta http-equiv="X-UA-Compatible" content="IE=edge">\n')
                fp_out.write('<link rel="stylesheet" href="github-markdown.css">\n')
            else:
                fp_out.write('<style type="text/css">body { font-family: arial, sans-serif; }</style>\n')
        elif "windows-%s" in line:
            fp_out.write(line.replace("windows-%s", f"windows-{codepage}") + "\n")
        else:
            fp_out.write(line + "\n")


def write_topic_footer(fp_out, template_parts):
    if template_parts is not None:
        fp_out.write(template_parts[1])
    else:
        fp_out.write("</BODY>\n</HTML>\n")


def _indent(fp_out, text: str, level: int):
    if level > 0:
        fp_out.write("\t" * level)
    fp_out.write(text)


def _ensure_markdown_css(template_path: str, out_dir: str) -> bool:
    """
    If github-markdown.css sits next to api.tem, copy it into out_dir.
    Returns True if out_dir/github-markdown.css exists and should be listed in .hhp.
    """
    dst_css = os.path.join(out_dir, "github-markdown.css")
    if template_path and template_path != "-":
        src_css = os.path.join(os.path.dirname(os.path.abspath(template_path)), "github-markdown.css")
        if os.path.isfile(src_css):
            if not (os.path.isfile(dst_css) and os.path.samefile(src_css, dst_css)):
                shutil.copyfile(src_css, dst_css)
            return True
    return os.path.isfile(dst_css)


def generate_chm_project(
    datafile: str,
    project_name: str,
    template_path: str,
    codepage: str,
    language: str,
    out_dir: str,
):
    os.makedirs(out_dir, exist_ok=True)
    cp_encoding = resolve_codepage_encoding(codepage)
    base_dir = os.path.dirname(os.path.abspath(datafile))
    template_parts = load_template(template_path)

    # Write topic HTML in cp{codepage} (with &#xxxx; fallback) when api.tem declares
    # windows-%s so hhc.exe Full-Text Search works natively for Russian/Polish CHMs;
    # otherwise write UTF-8 (for <meta charset="utf-8">).
    uses_windows_cp = bool(template_parts and template_parts[2])
    topic_encoding = cp_encoding if uses_windows_cp else "utf-8"
    topic_errors = "xmlcharrefreplace" if uses_windows_cp else "strict"

    has_css = _ensure_markdown_css(template_path, out_dir)
    nodes, articles = read_tsi_v4(datafile, fallback_encoding=cp_encoding)

    def make_filename(art_id: int) -> str:
        return f"{art_id}.html"

    local_links = {}
    for art in articles:
        if art.datatype not in ("Text", "V_Text"):
            raise ValueError(f"{art.name}: article must be pure text type (got {art.datatype})")
        local_links[art.name] = make_filename(art.id)

    project_files = []
    for art in articles:
        filename = make_filename(art.id)
        content = (
            _read_vtext_file(art.content, base_dir, fallback_encoding=cp_encoding)
            if art.datatype == "V_Text"
            else art.content
        )
        rendered, is_ready, is_markdown = process_article(content, local_links)
        topic_path = os.path.join(out_dir, filename)
        with open(topic_path, "w", encoding=topic_encoding, errors=topic_errors, newline="\n") as fp_cur:
            if is_ready:
                fp_cur.write(rendered)
            else:
                write_topic_header(fp_cur, art.name, template_parts, codepage, is_markdown)
                fp_cur.write(rendered)
                write_topic_footer(fp_cur, template_parts)
        project_files.append(filename)

    project_files.sort()

    proj_base = os.path.join(out_dir, project_name)

    with open(proj_base + ".hhp", "w", encoding=cp_encoding, errors="replace", newline="\n") as f_proj:
        write_project_header(f_proj, project_name, nodes[0].name, make_filename(nodes[0].art), language)
        for nm in project_files:
            f_proj.write(nm + "\n")
        if has_css:
            f_proj.write("github-markdown.css\n")

    index_meta = (
        f'<meta charset="windows-{codepage}">'
        if uses_windows_cp
        else '<meta charset="utf-8">'
    )
    with (
        open(proj_base + ".htm", "w", encoding=topic_encoding, errors=topic_errors, newline="\n") as f_index,
        open(proj_base + ".hhc", "w", encoding=cp_encoding, errors="xmlcharrefreplace", newline="\n") as f_toc,
    ):
        f_index.write(
            f"<HTML><HEAD>{index_meta}<TITLE>\nFile Locator\n</TITLE></HEAD>\n<BODY>\n"
        )
        write_toc_header(f_toc)

        node_level = -1
        for node in nodes:
            filename = make_filename(node.art)
            new_level = node.level

            for i in range(node_level, new_level, -1):
                _indent(f_toc, "</UL>\n", i)
                _indent(f_index, "</UL>\n", i)
            if new_level > node_level:
                _indent(f_toc, "<UL>\n", new_level)
                _indent(f_index, "<UL>\n", new_level)

            _indent(f_index, f'<LI><A HREF="{filename}">{html_escape(node.name)}</A>\n', new_level)

            _indent(f_toc, '<LI> <OBJECT type="text/sitemap">\n', new_level)
            toc_name = node.name.replace('"', "&quot;")
            _indent(f_toc, f'<param name="Name" value="{toc_name}">\n', new_level + 1)
            _indent(f_toc, f'<param name="Local" value="{filename}">\n', new_level + 1)
            _indent(f_toc, "</OBJECT>\n", new_level + 1)

            node_level = new_level

        for i in range(node_level, -1, -1):
            _indent(f_toc, "</UL>\n", i)
            _indent(f_index, "</UL>\n", i)

        f_toc.write("</BODY></HTML>\n")
        f_index.write("</BODY></HTML>\n")


def main(argv=None):
    args = sys.argv[1:] if argv is None else list(argv)
    # Supported invocations:
    #   4 args: <datafile> <lang> <templ> <codepage>            (outdir=".")
    #   5 args: <datafile> <lang> <templ> <codepage> <outdir>
    #   legacy 5/6 args with "tsi4" as arg 2 also supported.
    if len(args) == 6 and args[1] == "tsi4":
        datafile, _tsilib, language, tem, codepage, outdir = args
    elif len(args) == 5 and args[1] == "tsi4":
        datafile, _tsilib, language, tem, codepage = args
        outdir = "."
    elif len(args) == 5:
        datafile, language, tem, codepage, outdir = args
    elif len(args) == 4:
        datafile, language, tem, codepage = args
        outdir = "."
    else:
        raise SystemExit(
            "Usage: tp2hh.py <datafile.tsu> <language> <template|-> <codepage> [outdir]"
        )

    project_name = os.path.splitext(os.path.basename(datafile))[0]
    generate_chm_project(datafile, project_name, tem, codepage, language, outdir or ".")


if __name__ == "__main__":
    main()
