"""Minimal KiCad S-expression reader/writer (lists of str/float/int/Sym)."""
import re


class Sym(str):
    """Unquoted atom (keyword or number-like token)."""


TOKEN = re.compile(r'\s*(?:(\()|(\))|"((?:[^"\\]|\\.)*)"|([^\s()"]+))')


def parse(text):
    stack, out = [], []
    for m in TOKEN.finditer(text):
        open_, close, quoted, atom = m.groups()
        if open_:
            stack.append(out)
            out = []
        elif close:
            done, out = out, stack.pop()
            out.append(done)
        elif quoted is not None:
            out.append(re.sub(r'\\(.)', r'\1', quoted))
        elif atom is not None:
            out.append(Sym(atom))
    assert not stack, "unbalanced"
    return out[0]


def fmt(x):
    if isinstance(x, Sym):
        return x
    if isinstance(x, bool):
        return "yes" if x else "no"
    if isinstance(x, (int, float)):
        return f"{x:.4f}".rstrip("0").rstrip(".") if isinstance(x, float) else str(x)
    return '"' + str(x).replace("\\", "\\\\").replace('"', '\\"') + '"'


def dump(node, indent=0):
    """Tab-indented like KiCad: nested lists each on their own line."""
    if not isinstance(node, list):
        return fmt(node)
    split = next((i for i, x in enumerate(node) if isinstance(x, list)), len(node))
    head = " ".join([str(node[0])] + [fmt(x) for x in node[1:split]])  # the head is always a bare keyword
    if split == len(node):
        return f"({head})"
    pad = "\t" * indent
    inner = "\n".join(pad + "\t" + dump(k, indent + 1) for k in node[split:])
    return f"({head}\n{inner}\n{pad})"


def find(node, key):
    """Child lists whose head is `key`."""
    return [x for x in node if isinstance(x, list) and x and x[0] == key]


def first(node, key):
    found = find(node, key)
    return found[0] if found else None
