#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
"""Check the finite harness contract; this is not visual/IME qualification."""
import argparse
import json
from pathlib import Path
import subprocess


HERE = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binaries", type=Path, nargs="+")
    args = parser.parse_args()
    expected = []
    for line in (HERE / "workload.tsv").read_text().splitlines():
        if line and not line.startswith("#"):
            fields = line.split("\t")
            expected.append((fields[0], int(fields[3]), int(fields[4]),
                             None if fields[6] == "-" else
                             [int(value) for value in fields[6].split(",")]))
    for binary in args.binaries:
        command = [str(binary.resolve()), "--workload", str(HERE / "workload.tsv"),
                   "--iterations", "3"]
        run = subprocess.run(command, text=True, capture_output=True)
        if run.returncode == 77:
            raise SystemExit(f"UNAVAILABLE: {binary}: {run.stderr.strip()}")
        assert run.returncode == 0, (command, run.returncode, run.stderr, run.stdout)
        records = [json.loads(line) for line in run.stdout.splitlines()]
        assert len(records) == len(expected) + 1
        cases, summary = records[:-1], records[-1]
        assert summary["type"] == "summary" and summary["iterations"] == 3
        assert summary["cases"] == len(expected)
        assert summary["peak_rss_bytes"] > 0
        assert summary["run_cpu_s"] >= 0 and summary["run_wall_s"] > 0
        for record, (name, scalars, graphemes, offsets) in zip(cases, expected):
            assert record["id"] == name and record["scalars"] == scalars
            assert record["boundary_ok"] in (None, 1, True)
            if record["graphemes"] is not None:
                assert record["graphemes"] == graphemes
                assert record["carets"] == graphemes + 1
                assert record["edit_backspace_byte"] == offsets[-2]
            if not record["valid_utf8"]:
                assert record["glyphs"] is None and record["width_px"] is None
            if record["width_px"] is not None:
                assert record["glyphs"] >= 0 and record["missing"] >= 0
                # A pure line separator has no glyph run or selected font.
                if record["glyphs"] > 0:
                    assert record["font_files"]
        for option, value in (("--iterations", "0"), ("--iterations", "100001"),
                              ("--backend", "not-this-backend")):
            rejected = subprocess.run([str(binary.resolve()), option, value],
                                      capture_output=True)
            assert rejected.returncode == 2, (binary, option, rejected.returncode)
        print(f"PASS {binary.name}: {len(expected)} cases, metrics and bounded CLI")


if __name__ == "__main__":
    main()
