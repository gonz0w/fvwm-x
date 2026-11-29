#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
"""Build isolated, non-installed TEXT-01 prototypes without package downloads."""
import argparse
import json
import os
from pathlib import Path
import shlex
import subprocess


HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
BACKENDS = {
    "scalar": ("unicode.c", [], []),
    "utf8proc": ("unicode.c", ["libutf8proc"], ["TEXT_UTF8PROC"]),
    "libgrapheme": ("unicode.c", ["libgrapheme"], ["TEXT_GRAPHEME"]),
    "xft-scalar": ("shaping.c", ["xft", "fribidi", "x11", "fontconfig"],
                   ["TEXT_XFT"]),
    "harfbuzz": ("shaping.c", ["harfbuzz", "freetype2", "fontconfig"],
                 ["TEXT_HARFBUZZ"]),
    "pangoxft": ("shaping.c", ["pangoxft", "pangoft2", "x11", "fontconfig"],
                 ["TEXT_PANGO_XFT"]),
    "pangocairo": ("shaping.c", ["pangocairo", "pangoft2", "fontconfig"],
                   ["TEXT_PANGO_CAIRO"]),
}


def pkg(*args):
    return subprocess.check_output(["pkg-config", *args], text=True).strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--backend", choices=[*BACKENDS, "xtext", "all"],
                        default="scalar")
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    # No production feature macros are needed by these standalone prototypes.
    (out / "config.h").write_text("/* Isolated text-evaluation config. */\n")
    backends = [*BACKENDS, "xtext"] if args.backend == "all" else [args.backend]
    for name in backends:
        if name == "xtext":
            command = [os.environ.get("GO", "go"), "build", "-mod=vendor",
                       "-o", str(out / name), str(HERE / "xtext.go")]
            cwd = ROOT / "bin/FvwmPrompt"
        else:
            source, packages, defines = BACKENDS[name]
            version = pkg("--modversion", packages[0]) if packages else "builtin"
            flags = shlex.split(pkg("--cflags", "--libs", *packages)) if packages else []
            command = [*shlex.split(os.environ.get("CC", "cc")), "-std=c11",
                       "-D_POSIX_C_SOURCE=200809L", "-D_DARWIN_C_SOURCE",
                       "-Wall", "-Wextra", "-Werror",
                       "-O2", "-I" + str(out), "-I" + str(ROOT),
                       '-DTEXT_BACKEND="' + name + '"',
                       '-DTEXT_LIBRARY_VERSION="' + version + '"',
                       *["-D" + define for define in defines],
                       str(HERE / "main.c"), str(HERE / source),
                       "-o", str(out / name), *flags]
            cwd = ROOT
        print(json.dumps({"type": "build", "backend": name,
                          "cwd": str(cwd), "command": command}), flush=True)
        subprocess.run(command, cwd=cwd, check=True)


if __name__ == "__main__":
    main()
