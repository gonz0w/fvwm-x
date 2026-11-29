# Assistive row viewport, scale, capacity and disabled profile

Owner #57, base merged PR417 `30074d89c`. This combined qualification changes
only the client fixture and records; production remains unchanged. Full #57 and
#54 remain open. Physical #79/#222 stay flagged, #43/#80 parked.
[Machine receipt](VERIFICATION-2026-11-29-FORM-ASSISTIVE-BOUNDARIES.json) pins
source versions, build targets, batch command results and all56 guest artifact hashes.

## Actual row and theme checkpoint

Six entries use the supported ListViewport maximum of two columns and two
visible lines. Offscreen rows initially export VISIBLE but not SHOWING, with
bounds(-1,-1,0,0). Focusing row5 reveals it without selecting. Selection then
sets only row5; native generation/focus/bitmap packets independently confirm the
client state. Actual AT-SPI FOCUSED state, selected membership and row IDs remain
stable through acknowledged 100% → 200% → 100% transitions, with applied
quarters, epochs and atoms matching requests.
Visible cells are contained and nonoverlapping in actual native list pixels.

| Native Form configuration | Actual container bounds at100 /200 /100 | Result |
| --- | --- | --- |
| Slate, Sans12 | [30,70,672,150] / [40,120,1344,300] / [30,70,672,150] | Five row/scale groups pass; exit0, no forced kill. |
| Dune, Serif12 | [30,70,672,150] / [40,120,1344,300] / [30,70,672,150] | Same checks pass; exit0, no forced kill. |
| Enlarged Classic, Mono18 | [30,79,960,204] / [40,138,1920,408] / [30,79,960,204] | Corrected complete capture and checks pass; exit0, no forced kill. |

These are isolated theme configurations from the retained PR410 recipes, not a
whole installed-desktop theme claim. Captures at100/200 were visually inspected:
labels including Café, selected cells, input and Apply fit and remain readable.
The fixture explicitly doubles/restores its owned Form size after scale adoption
to keep comparable viewport capacity. It does not claim production automatically
doubles arbitrary windows, nor qualify a core producer or physical monitor.

The first Classic assertions passed but its1920-pixel list exceeded the1600-pixel
root at200%, clipping the capture. Preserve that receipt and image as incomplete
visual qualification. One diagnosed fixture correction adds a row-only bounded
`--row-screen-width` option; only Classic was repeated on2400×1000. The corrected
capture shows the complete frame, right edge and scrollbar. Other checks retain
their unchanged1600-pixel default and original fixture hash714d0240. Final Classic
uses hash8b2034cf. No product correction or repeated full campaign was needed.

## Export limits and feature absence

The exact-cap scene has250 rows plus application/dialog/label/input/list/button:
all256 unique objects are traversed, every child is present through `Entry 250 Café`, and selection still works. The251-row scene would need257 objects; no Form
application or partial export is observed during a bounded3-second interval,
while the native F12 command executes exactly once. Its enabled ELF is identical
to the passing exact-cap control. The launcher independently reports enabled.
This supports the source's complete-tree capacity refusal; absence alone is not
proof of a refusal cause, optional-service reliability or successful transport.

A fresh owner-controlled Meson `session-dbus=disabled` Form profile builds in122
steps, including its library dependencies and both policy executables. Native
form-list and form-accessibility tests pass. Readelf and ldd show no direct or
transitive libdbus linkage. With an enabled launcher, its small Form exports
nothing for3seconds and still executes exactly one native keyboard command.
Both capacity scenes and the disabled scene exit0 without forced kill.
The disabled build uses14,408KiB under the1GiB bound; this is a full Form build,
not a whole-WM build, staged install or universal disabled-profile qualification.

Enabled ELF remains PR417's
`96743e042414d3da409b6dd61503bc95724cb8a8b81d0c22f42cb15370d92b43`;
disabled ELF is
`5cccfa8b8fc84f40c909ae74a45d2f684dea505fc453562a67a6df857b01fe08`.
All21 tracked module C/header inventory entries match the candidate. A broad lab
glob also found two held preedit experiment files; both enabled/disabled Meson
target records exclude them. They remain preserved. Neither Form target compiles them. Do not mistake retained lab files for selected product source.

## Execution, reuse and delivery

Owned Ubuntu24.04 ARM64/Linuxkit6.12.76 Docker VM, CPU2/RAM8GiB/pids512, existing
SDK/dependencies. No package download, new VM or other-resource change. This is
native-architecture Linux ELF in Docker Desktop's VM, not physical or native
sanitizer qualification. Existing legacy initializer warnings remain in the build
log; no new production code was compiled into the enabled binary.

The single initial campaign has six passing assertion profiles; preserve the
Classic visual defect and its one focused corrected repeat. Pre-run review added
actual FOCUSED assertions and qualified no-export interpretation. PR417 selected/
queued/stale/hidden/ordinary8 and PR416 input/text/cost evidence remain reusable
for unchanged inputs. No blanket matrix or manual/localization pass was run.

From the source root in the provisioned lab, use fresh output directories:

```sh
PYTHONPATH=tests/live_x /usr/bin/python3 tests/live_x/form_atspi_live.py \
    --module FORM --artifacts-dir NEWDIR --row-boundaries
```

The other independent profiles use `--export-limit`, `--export-over-limit` or
`--adapter-disabled`. Enlarged Classic adds `--row-screen-width 2400`,
`--font 'xft:DejaVu Sans Mono:size=18'`, `--foreground '#ffffe0'` and
`--background '#252550'` to the row profile. `--capture CAPTURE` is optional.
Batch command records are retained in run-checkpoint.py and checkpoint-results.json.
The standalone Slate and corrected Classic invocations can be reconstructed from
the flags above; their full argv was not saved in those records. Corrected
Classic uses the wider screen; other profiles keep their recorded defaults.

Repository/link/working/staged whitespace and Python compilation pass. Separate
final review and signed actual-author DCO/canonical tree verification gate merge.
Other five targets, staged installs, native sanitizers, physical input/display,
broader control/focus inventory and other modules remain under open #57. Large
collections above the unchanged export limit are still unsupported by this
adapter. No segmentation/shaping dependency or new product option is adopted.

All56 guest files match the captured inventory; final fixture matches current
source. Owned lab is stopped (exited/running=false) with both build profiles and
all prior assets preserved. Evidence cap30MiB, disabled build cap1GiB, lab
increment8GiB and host reserve200GiB hold. Preserve failures, binaries and captures
through support/review; no cleanup or deletion was selected.
