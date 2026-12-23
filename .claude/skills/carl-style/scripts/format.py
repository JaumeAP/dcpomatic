"""Give the C++ lines that a branch adds the layout of Carl's code.

usage: format.py <checkout> <base> [--apply]

Only lines that differ from the merge base with <base> (new files included) are looked at; Carl's own lines are
never touched, even if the branch indents them further.
Without --apply it prints what it would change.  Exit status: 0 nothing to do (or applied), 1 changes needed.

clang-format's proposal is taken only where it changes the spaces inside a line.  Where it would join, split or
re-indent lines (static on its own line, the place of the closing bracket of a long call, a method's brace) Carl
writes both ways, or clang-format cannot do what he does, so those are left as they are.
"""

import difflib
import re
import subprocess
import sys
from pathlib import Path

CONFIG = Path(__file__).resolve().parent.parent / "carl.clang-format"


def run(*args: str, text: str | None = None) -> str:
    r = subprocess.run(args, input=text, capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"{' '.join(args[:4])}: {r.stderr[:500]}")
    return r.stdout


def our_lines(repo: str, base: str) -> dict[str, set[int]]:
    """{file: numbers of the lines added since the merge base}, for C++ files outside grok"""
    out: dict[str, set[int]] = {}
    name = ""
    diff = run("git", "-C", repo, "diff", "-w", "-U0", "--no-color", "--no-ext-diff", base, "--", "*.cc", "*.h", "*.mm", ":!src/lib/grok")
    for line in diff.split("\n"):
        if line.startswith("+++ "):
            name = line[6:] if line.startswith("+++ b/") else ""
        m = re.match(r"^@@ -\S+ \+(\d+)(?:,(\d+))? @@", line)
        if m and name:
            start, count = int(m.group(1)), int(m.group(2) or 1)
            out.setdefault(name, set()).update(range(start, start + count))
    for name in run("git", "-C", repo, "ls-files", "--others", "--exclude-standard", "--", "*.cc", "*.h", "*.mm").split("\n"):
        if name:
            out[name] = set(range(1, len((Path(repo) / name).read_bytes().split(b"\n")) + 1))
    return {f: n for f, n in out.items() if n}


def gaps(line: str) -> tuple[str, list[str]]:
    """The characters of a line that are not spaces, and the space before each of them"""
    parts = re.findall(r"(\s*)(\S)", line.strip())
    return "".join(c for _, c in parts), [g for g, _ in parts]


def take(old: str, new: str) -> str:
    """@old with clang-format's spacing, but for the places where Carl does something else"""
    text, before = gaps(old)
    _, after = gaps(new)
    out = ""
    for i, c in enumerate(text):
        # Braces: he writes f({a, b}) and vector<int>{1} but `= { a }' and `return { a }'.  Two or more spaces are a
        # column that was lined up by hand.  function<void (int)> and signal<void ()> have a space.
        keep = "{" in text[max(i - 1, 0) : i + 1] or "}" in text[max(i - 1, 0) : i + 1] or len(before[i]) > 1
        keep = keep or (c == "(" and re.search(r"(function|signal)<[^()]*$", out) is not None)
        out += (before[i] if keep else after[i]) + c
    # One pair of braces, straight after a word, a template or a bracket
    compact = re.sub(r"(?<=[\w>(])\{ ([^{}]+) \}", r"{\1}", out)
    strings = r'"(?:[^"\\]|\\.)*"'
    return compact if re.findall(strings, compact) == re.findall(strings, out) else out


def spacing(lines: list[str], formatted: list[str], ours: set[int]) -> dict[int, str]:
    """{index: new line} where clang-format changes only spaces after the indentation of one of our lines"""
    out: dict[int, str] = {}
    for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(None, lines, formatted, autojunk=False).get_opcodes():
        if i2 - i1 != j2 - j1:
            continue
        for i, new in zip(range(i1, i2), formatted[j1:j2]):
            old = lines[i]
            # Spaces inside a string would be lost by take(), and clang-format never changes them
            if i + 1 not in ours or gaps(old)[0] != gaps(new)[0] or re.search(r"for \(.*; ;", old) or re.match(r"\s*(//|/?\*|#)", old):
                continue
            indent = old[: len(old) - len(old.lstrip())]
            wanted = indent + take(old, new)
            if wanted != old.rstrip():
                out[i] = wanted
    return out


def layout(name: str, lines: list[str], ours: set[int]) -> list[str]:
    """What clang-format cannot see; reported, not changed"""
    out = []
    comment = False
    for i, line in enumerate(lines):
        inside = comment or line.lstrip().startswith("/*")
        comment = inside and "*/" not in line
        if inside or i + 1 not in ours:
            continue
        if re.match(r"^ {2,}[^ *]", line):
            out.append(f"{name}:{i + 1}: indented with spaces, not tabs")
        if name.endswith(".cc") and line == "}" and i + 3 < len(lines):
            after = lines[i + 1 : i + 4]
            if any(after) and not (after[0] == "" and after[1] == "" and after[2] != "") and not re.match(r"^(#|}|BOOST_|namespace)", next(x for x in after if x)):
                out.append(f"{name}:{i + 1}: not two blank lines after a function")
    return out


def main() -> int:
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    repo, apply = sys.argv[1], "--apply" in sys.argv[3:]
    base = run("git", "-C", repo, "merge-base", sys.argv[2], "HEAD").strip()
    clang_format = run("xcrun", "--find", "clang-format").strip()
    changed = 0
    notes: list[str] = []
    for name, ours in sorted(our_lines(repo, base).items()):
        path = Path(repo) / name
        source = path.read_bytes().decode("utf-8")
        lines = source.split("\n")
        formatted = run(clang_format, f"--style=file:{CONFIG}", f"--assume-filename={name}", text=source).split("\n")
        new = spacing(lines, formatted, ours)
        for i, line in enumerate(lines):
            if i + 1 in ours and new.get(i, line) != new.get(i, line).rstrip():
                new[i] = new.get(i, line).rstrip()
        for i, line in sorted(new.items()):
            print(f"{name}:{i + 1}\n- {lines[i]}\n+ {line}")
            lines[i] = line
        changed += len(new)
        if new and apply:
            path.write_bytes("\n".join(lines).encode("utf-8"))
        notes += layout(name, lines, ours)
    print("\n".join(notes))
    print(f"{changed} lines {'changed' if apply else 'to change'}, {len(notes)} to look at")
    return 0 if apply or not (changed or notes) else 1


if __name__ == "__main__":
    sys.exit(main())
