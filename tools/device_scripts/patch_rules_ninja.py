"""Patch build/CMakeFiles/rules.ninja for Windows (long command lines + ccache).

Run after every `idf.py reconfigure`, then build with `cd build && ninja`.
"""
import os
import sys

DEFAULT = r"D:\PI\esp-claw\application\edge_agent\build\CMakeFiles\rules.ninja"


def main() -> int:
    path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT
    if not os.path.isfile(path):
        print(f"rules.ninja not found: {path}")
        return 1

    s = open(path, encoding="utf-8").read()
    s = s.replace("command = ccache ${LAUNCHER}", "command = ${LAUNCHER}")

    out = []
    patched = 0
    for ln in s.split("\n"):
        if "$DEFINES $INCLUDES $FLAGS" in ln and "command = " in ln:
            ln = ln.replace("$DEFINES $INCLUDES $FLAGS", "@$out.rsp")
            out += [ln, "  rspfile = $out.rsp", "  rspfile_content = $DEFINES $INCLUDES $FLAGS"]
            patched += 1
        else:
            out.append(ln)

    open(path, "w", encoding="utf-8", newline="\n").write("\n".join(out))

    # keep ninja from re-running cmake and undoing the patch
    for f in (path, os.path.join(os.path.dirname(os.path.dirname(path)), "build.ninja")):
        if os.path.isfile(f):
            os.utime(f, None)

    print(f"patched {patched} compile rules in {path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
