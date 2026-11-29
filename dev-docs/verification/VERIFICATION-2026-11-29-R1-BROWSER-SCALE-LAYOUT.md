# R1 browser scale and feedback checkpoint

Issues [#69](https://github.com/gonz0w/fvwm-x/issues/69) and
[#51](https://github.com/gonz0w/fvwm-x/issues/51). Baseline `bc4aa0abe`.

- F1 Details now includes the optional Transfer summary. A long summary that
  exceeds the parent label viewport can be read from the same frozen Details
  snapshot as other values. The extra section is conditional on Transfer being
  enabled. The existing byte and chunk limits still apply.
- When the F7 expanded view cannot fit, the refusal starts with the shortcut
  and the action needed to retry. The regression test also checks that the
  current view and selection are preserved.

## Grouped checks

| Check | Result |
| --- | --- |
| ARM64 Linux incremental browser build and complete browser Go package | Passed |
| Enlarged Classic at 2× on the baseline browser and Form | Passed after repairing the fixture's theme query |
| Slate Dark and enlarged Classic in Xorg with the dummy RandR output | Both passed a live 2× → 1× → 1.25× → 1.5× → 2× sweep within one browser session per theme |
| Repository `make check`, Python syntax and CLI, and patch whitespace | Passed |

The sweep changes the output millimetres with RandR and reads back Form's
current and desired scale factors and epochs. It checks that the original
Form window and resource generation survive, the controls fit inside the
client window, selection survives, and both editable fields retain their
draft bytes and cursors. The browser regression tests cover long Transfer
snapshot reconstruction, opt-out, snapshot lifetime and the bounded F7 refusal.
Geometry in the recorded sweep is control geometry. Full-value recovery is
tested by the browser package.

The first baseline attempt stopped at theme readiness while waiting for a
legacy settings echo. The fixture now uses the typed settings snapshot and
still requires the requested palette, appearance and transparency settings.
The macOS host Go run encountered fixture path and socket failures. The
entire browser package passed on the Linux target.

Reused the previous [three-theme disclosure qualification](VERIFICATION-2026-10-27-BROWSER-DISCLOSURE.md)
and [Form startup checks](VERIFICATION-2026-10-27-FORM-STARTUP.md).
No new full platform matrix was run. Broader support, physical monitor and
assistive checks under #69 and #51 remain open.

The local run directory is
`builddir/codex-2026-11-29/r1-browser-scale-layout/native`. See
`product-checks.log`, `baseline-recheck.log`, `candidate.log`, and the
per-theme `evidence.json` files in
`candidate/browser-disclosure-s_fu6b7b`.

```sh
PYTHONPATH=tests/live_x python3 -B tests/live_x/browser_disclosure_live.py \
  --build builddir-bsd/docking-product --artifacts-dir /evidence/candidate \
  --profiles slate-dark classic-large --xorg-config tests/live_x/xorg-dummy.conf \
  --scale 2 --editable-continuity-only --scale-sweep
```
