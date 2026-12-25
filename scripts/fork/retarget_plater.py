#!/usr/bin/env python3
"""Point document-owned GUI classes at their own Plater instead of "the current one".

Upstream reaches the plater through wxGetApp().plater() everywhere. With several
document windows open that is whichever window happens to be active, so classes that
belong to one document have to use the plater that created them. The substitution is
mechanical and touches hundreds of lines, which makes it the worst possible thing to
carry as a patch. So it is not carried: it is regenerated from upstream's code.

    retarget_plater.py --write   rewrite the files listed in RULES
    retarget_plater.py --check   fail if a lookup exists that nobody has looked at

--check is what catches the dangerous case: upstream adds a new wxGetApp().plater()
to one of these files, it merges without a conflict, and it acts on the wrong window.

What a lookup becomes depends on the function it sits in:
  * a member function of the class     -> the class's own expression (m_plater)
  * a lambda in one, not capturing     -> same, and `this` is added to the captures
  * a static member or free function   -> left alone; there is no object to ask
  * comments, strings and `#if 0`      -> left alone
Lookups left alone must be listed in KEEP, with the reason.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GUI = "src/slic3r/GUI/"

# file -> (header declaring the class, {class: substitutions})
# A bare string is shorthand for "the plater, and nothing else".
RULES = {
    GUI + "GLCanvas3D.cpp": (GUI + "GLCanvas3D.hpp", {
        "GLCanvas3D": "m_plater",
        "GLCanvas3D::LayersEditing": "m_canvas.plater()",
        "GLCanvas3D::Labels": "m_canvas.plater()",
        "GLCanvas3D::WipeTowerInfo": "m_plater",
    }),
    GUI + "GUI_ObjectList.cpp": (GUI + "GUI_ObjectList.hpp", {
        "ObjectList": {
            "plater()": "m_plater",
            "model()": "m_plater->model()",
            "preset_bundle": "m_preset_bundle",
            "mainframe": "m_main_frame",
            "params_panel()": "m_main_frame->params_panel()",
        },
    }),
}

# (file, function) -> why the application-wide lookup is right there.
KEEP = {
    (GUI + "GLCanvas3D.cpp", "string_getter"):
        "C callback for the undo/redo popup, which is only open in the active window",
    (GUI + "GLCanvas3D.cpp", "search_string_getter"):
        "C callback for the search popup, which is only open in the active window",
    (GUI + "GLCanvas3D.cpp", "GLCanvas3D::clear_isolated_volumes_cache"):
        "static: clears a cache that every canvas shares",
    # File-local helpers of actions the user takes in a window, which makes it the active one.
    (GUI + "GUI_ObjectList.cpp", "model_object_uses_mixed_filament"): "helper of a user action",
    (GUI + "GUI_ObjectList.cpp", "create_mesh"): "helper of a user action",
    (GUI + "GUI_ObjectList.cpp", "get_min_layer_height"): "helper of a user action",
    (GUI + "GUI_ObjectList.cpp", "get_max_layer_height"): "helper of a user action",
    (GUI + "GUI_ObjectList.cpp", "?"): "constructor initialiser: fallback when a list has no window",
}


def lookup(names):
    alternatives = "|".join(re.escape(n) for n in names)
    return re.compile(r"(?:(?:Slic3r::)?GUI::)?wxGetApp\(\)\.(%s)(?!\w)" % alternatives)


LAMBDA = re.compile(r"\[([^\[\]]*)\]\s*(?:\([^{}]*\)\s*)?(?:mutable\s*)?(?:noexcept\s*)?(?:->\s*[\w:<>*&\s]+)?$", re.S)
FUNC = re.compile(r"((?:\w+::)*)(~?\w+)\s*\([^;{}]*$", re.S)
CONTROL = {"if", "for", "while", "switch", "catch", "return", "sizeof"}


def blank_noncode(src):
    """Same-length copy of src with comments, literals and `#if 0` blocks blanked."""
    pat = re.compile(r'//[^\n]*|/\*.*?\*/|R"\((?:.|\n)*?\)"|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
    blank = lambda s: re.sub(r"[^\n]", " ", s)
    out = pat.sub(lambda m: blank(m.group()), src)
    lines, dead, depth = out.split("\n"), False, 0
    for i, line in enumerate(lines):
        s = line.strip()
        if not dead and re.match(r"#\s*if\s+0\b", s):
            dead, depth = True, 1
        elif dead:
            if re.match(r"#\s*if", s):
                depth += 1
            elif re.match(r"#\s*endif", s):
                depth -= 1
            if depth == 0 or (depth == 1 and re.match(r"#\s*(else|elif)", s)):
                dead = False
        if dead:
            lines[i] = " " * len(line)
    return "\n".join(lines)


def static_members(header):
    return set(re.findall(r"\bstatic\s+[^;(){}=]*?\b(\w+)\s*\(", blank_noncode(header)))


def scopes_at(code, offsets):
    """For each offset: list of (kind, name or capture span), outermost first."""
    result, stack, start = {}, [], 0
    todo = sorted(offsets)
    for m in re.finditer(r"[{};]", code):
        while todo and todo[0] < m.start():
            result[todo.pop(0)] = list(stack)
        ch = m.group()
        if ch == "{":
            head = code[start:m.start()]
            lam = LAMBDA.search(head)
            if lam:
                stack.append(("lambda", (start + lam.start(1), start + lam.end(1))))
            elif not any(k == "func" for k, _ in stack):
                if re.search(r"\b(namespace|class|struct|enum|union)\b[^()]*$", head):
                    stack.append(("scope", None))
                else:
                    # drop a constructor's initialiser list before looking for the name
                    f = re.search(r"((?:\w+::)*)(~?\w+)\s*\(", re.sub(r"^\s*#.*$", "", head, flags=re.M))
                    stack.append(("func", f.group(1) + f.group(2)) if f and f.group(2) not in CONTROL else ("scope", None))
            else:
                stack.append(("block", None))
        elif ch == "}" and stack:
            stack.pop()
        start = m.end()
    for o in todo:
        result[o] = list(stack)
    return result


def process(path):
    """-> (new source, lookups left alone as [(line, function)])"""
    header, classes = RULES[path]
    classes = {c: {"plater()": r} if isinstance(r, str) else r for c, r in classes.items()}
    src = (ROOT / path).read_bytes().decode("utf-8")
    code = blank_noncode(src)
    statics = static_members((ROOT / header).read_bytes().decode("utf-8"))
    hits = list(lookup({n for r in classes.values() for n in r}).finditer(code))
    scopes = scopes_at(code, [h.start() for h in hits])
    edits, left = {}, []
    for h in hits:
        stack = scopes[h.start()]
        func = next((n for k, n in stack if k == "func"), "?")
        func = re.sub(r"^(Slic3r::)?GUI::", "", func)
        cls, _, name = func.rpartition("::")
        if h.group(1) not in classes.get(cls, {}) or name in statics:
            left.append((src.count("\n", 0, h.start()) + 1, func))
            continue
        edits[(h.start(), h.end())] = classes[cls][h.group(1)]
        for kind, span in stack:
            if kind == "lambda":
                caps = [c.strip() for c in src[span[0]:span[1]].split(",") if c.strip()]
                if not {"this", "=", "&", "*this"} & set(caps):
                    edits[span] = ", ".join(["this"] + caps)
    for (a, b), text in sorted(edits.items(), reverse=True):
        src = src[:a] + text + src[b:]
    return src, left


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write", action="store_true")
    mode.add_argument("--check", action="store_true")
    args = ap.parse_args()
    bad = 0
    for path in RULES:
        new, left = process(path)
        old = (ROOT / path).read_bytes().decode("utf-8")
        if args.write and new != old:
            (ROOT / path).write_bytes(new.encode("utf-8"))
            print(f"rewrote {path}")
        elif args.check and new != old:
            print(f"{path}: has lookups that --write would retarget")
            bad += 1
        for line, func in left:
            if (path, func) not in KEEP:
                print(f"{path}:{line}: application-wide lookup in {func}, needs a decision")
                bad += 1
    if bad:
        print(f"{bad} problem(s). Retarget by hand, or add to KEEP with the reason.")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
