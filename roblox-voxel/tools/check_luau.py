"""Lightweight structural check for the Luau sources (no Lua toolchain needed).

Tokenizes each file and verifies that block keywords (function/if/do/repeat)
match their terminators (end/until), that brackets balance, and that
if/elseif have a `then` and for/while have a `do`.
"""
import re
import sys
from pathlib import Path

TOKEN = re.compile(r"""
    (?P<comment>--\[(?P<ceq>=*)\[.*?\](?P=ceq)\]|--[^\n]*)
  | (?P<lstring>\[(?P<seq>=*)\[.*?\](?P=seq)\])
  | (?P<string>"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'|`(?:\\.|[^`\\])*`)
  | (?P<number>0[xX][0-9a-fA-F_]+|\d[\d_]*(?:\.\d*)?(?:[eE][+-]?\d+)?|\.\d+)
  | (?P<name>[A-Za-z_][A-Za-z0-9_]*)
  | (?P<op>\.\.\.|\.\.|==|~=|<=|>=|//|::|->|[-+*/%^#<>=(){}\[\];:,.])
  | (?P<ws>\s+)
  | (?P<bad>.)
""", re.S | re.X)


def check(path):
    src = path.read_text(encoding="utf-8")
    errors = []
    stack = []  # (kind, line)
    pending = []  # expected 'then'/'do' (kind, line)
    line = 1
    for m in TOKEN.finditer(src):
        text = m.group(0)
        kind = m.lastgroup
        if kind in ("comment", "ws", "string", "lstring", "number"):
            line += text.count("\n")
            continue
        if kind == "bad":
            errors.append(f"{path}:{line}: unexpected character {text!r}")
            continue
        if kind == "name":
            if text in ("function", "repeat"):
                stack.append((text, line))
            elif text == "if":
                stack.append(("if", line))
                pending.append(("then", line))
            elif text == "elseif":
                if not stack or stack[-1][0] != "if":
                    errors.append(f"{path}:{line}: elseif outside if")
                pending.append(("then", line))
            elif text == "else":
                if not stack or stack[-1][0] != "if":
                    errors.append(f"{path}:{line}: else outside if")
            elif text in ("for", "while"):
                pending.append(("do", line))
            elif text == "then":
                if not pending or pending[-1][0] != "then":
                    errors.append(f"{path}:{line}: unexpected then")
                else:
                    pending.pop()
            elif text == "do":
                if pending and pending[-1][0] == "do":
                    pending.pop()
                stack.append(("do", line))
            elif text == "end":
                if not stack or stack[-1][0] not in ("function", "if", "do"):
                    errors.append(f"{path}:{line}: unexpected end (stack top {stack[-1] if stack else None})")
                else:
                    stack.pop()
            elif text == "until":
                if not stack or stack[-1][0] != "repeat":
                    errors.append(f"{path}:{line}: unexpected until")
                else:
                    stack.pop()
        elif kind == "op":
            if text in "({[":
                stack.append((text, line))
            elif text in ")}]":
                want = {")": "(", "}": "{", "]": "["}[text]
                if not stack or stack[-1][0] != want:
                    errors.append(f"{path}:{line}: unbalanced {text} (stack top {stack[-1] if stack else None})")
                else:
                    stack.pop()
    for k, ln in stack:
        errors.append(f"{path}:{ln}: unclosed {k}")
    for k, ln in pending:
        errors.append(f"{path}:{ln}: missing {k}")
    return errors


def main():
    root = Path(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent / "src")
    files = sorted(root.rglob("*.luau"))
    errors = []
    for f in files:
        errors += check(f)
    for e in errors:
        print(e)
    print(f"checked {len(files)} files, {len(errors)} problems")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
