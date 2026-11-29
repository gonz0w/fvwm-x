# R1 browser accessibility and module scale checkpoint

The tested product source is `85d891e05` (PR405). The product sources are
identical on the checkpoint base `ca8c3b0ab`. This batch updates test
fixtures and acceptance evidence.

## Browser (#69)

| Acceptance | Evidence |
| --- | --- |
| Bounded native list/grid, generation and stable ID schemas, incremental sort/filter snapshots | [Collection refresh](VERIFICATION-2026-10-23-COLLECTION-REFRESH.md) and [browser provider binding](VERIFICATION-2026-10-23-BROWSER-LIVE-ADOPTION.md). |
| Keyboard controls, selection, focus, drafts and producer lifetime | [Three-theme browser continuity](VERIFICATION-2026-10-27-BROWSER-CONTINUITY.md) covers 4,096 entries, stable 27 native children across 14 layout changes, stale callbacks, tear-down and restart. [Input continuity](VERIFICATION-2026-10-27-FORM-POINTER-PASTE.md) covers pointer targeting, paste, cursor placement and exact retained drafts. |
| Clipped values, enlarged text and scale | [Scaled focus and clipping](VERIFICATION-2026-10-27-FORM-READABILITY.md), [read-only Details](VERIFICATION-2026-10-27-BROWSER-DISCLOSURE.md) and [PR405](VERIFICATION-2026-11-29-R1-BROWSER-SCALE-LAYOUT.md) cover all four monitor factors, F1 disclosure, retry guidance and two-theme continuity on current code. The paired enlargement run below covers independent text growth. |
| Installed handoff and configurations | The [installed Files-menu handoff](VERIFICATION-2026-10-28-FILES-BROWSER-HANDOFF.md) and [bus-disabled staged browser](VERIFICATION-2026-11-01-Q67-NOBUS.md) establish installed discovery, reuse and clean Escape. The [manual](../../doc/fvwm-file-browser.adoc) and [captured theme examples](../../doc/development-preview.md#browser-view-continuity-and-keyboard-actions) describe the browser using the accepted providers and actions. |
| Affected portable behavior | Same focused generation, disclosure, layout, selection and view-switch cases on the supported OS/architecture profiles listed below. Retain the earlier provider-cycle and installed results at their tested scope. |

The Xorg dummy check ran the same Classic configuration and complete
keyboard/read-only Details scene at Sans 10 pt and Sans 20 pt, both with
Form confirming 1×. The parent filter and Details input each grew from 30
to 46 pixels high. Keyboard paging, complete selected values, right-edge
redraw and cleanup passed in both runs. The prior
[locale closeout](VERIFICATION-2026-11-29-R1-LOCALE-CLOSEOUT.md)
supplies separate real CJK/Georgian/Arabic and Compose evidence.

| Support profile | Passed cases | SHA-256 of test log |
| --- | ---: | --- |
| Ubuntu 24.04 ARM64 | 19 | `5829d74c993d415b0ded57549d7b223961d92789995d8d89b6c91d9052433f72` |
| Ubuntu 24.04 AMD64 | 19 | `5a52cfd32049df9437d43c40b44824f67854a54fcfa68ae160cb6653fe2e737c` |
| FreeBSD 15.1 ARM64 | 19 | `5829d74c993d415b0ded57549d7b223961d92789995d8d89b6c91d9052433f72` |
| FreeBSD 15.1 AMD64 | 19 | `691a75ed0a324e559607dc631494f1f4ca79e7eb11b8e0afe4c3a21b26c234cd` |
| OpenBSD 8.0 ARM64 | 19 | `5829d74c993d415b0ded57549d7b223961d92789995d8d89b6c91d9052433f72` |
| OpenBSD 8.0 AMD64 | 19 | `1cf5ab904b88b7d8f0d7155c92a3f435a0217e96f90daff494aa589f5ebabecb` |

The four BSD test executables ran in disposable guests with those kernels.
AMD64 BSD used CPU emulation, and Linux AMD64 ran in the local AMD64
container profile. These are browser policy/transport-side cases. The
real keyboard, layout and RandR cases above ran on Linux ARM64. Existing
build and staged results retain their original product/target scope. #69 stays
open for current native Form/browser build and representative X checks on
the affected profiles beyond Linux ARM64. The older installed docking
builds precede the current Form locale/input changes. Reuse source-matched
builds where available and run one browser/Details scene per missing
profile, carrying forward the live mixed-output and three-theme results.

## Module scale (#51)

The [shipped consumer inventory](../decisions/MODULE-UI-SCALE-HANDOFF-2026-10-27.md)
records where R1 adopts MonitorUI and where modules retain their documented
actual-pixel or configured geometry. The executed Linux native probe
and receiver policy cover startup factors, mixed-output ownership, stable
200×120 actual client pixels when moving to the 2× output, partial snapshot
refusal, replay, monitor removal and successor receipt. Running `Read` on
a later config reached both scale declarations and logged that policy was
finalized. Its subsequent complete snapshot was identical to the one
before that read.

The current enlarged Classic viewport scene passed mixed-output movement,
all four requested scale factors, focus and draft/raster checks, layout
refusal and retry, removal of the 2× output and a clean successor browser.
The first run stopped waiting for a retired theme echo. Its typed replacement
preserves the expected appearance/settings check. A second run reached the
enlargement retry setup and exposed insufficient room at the fixture's
placement. The fixture now moves the same window within its monitor before
retrying when necessary. The third run confirmed output removal but queried
a successor Form alias already retired by the first full provider snapshot.
The final run waits for that committed snapshot before taking the successor
window identity. Native product inputs stayed fixed across those attempts.

Platform Go test execution covers the browser. Broader native-module
coverage still needs matching C consumer build and runtime evidence on
the affected support profiles. The manifest links already accepted
Pinboard, notifications, tray and Form observations at their tested scope.

## Separate accessibility and physical checks

AT-SPI with a real assistive client remains under
[#57](https://github.com/gonz0w/fvwm-x/issues/57), and external IME and
shaping under [#54](https://github.com/gonz0w/fvwm-x/issues/54).
Use real mixed-DPI displays for physical connector movement, hotplug,
readability and input/display behavior under #51 and
[#79](https://github.com/gonz0w/fvwm-x/issues/79). Physical docking
remains under [#222](https://github.com/gonz0w/fvwm-x/issues/222).
Xorg dummy checks demonstrate X extension behavior without that hardware.
#43 and #80 remain parked.

Raw logs and source/binary identities are in
`builddir/codex-2026-11-29/r1-scale-platform-accessibility`. This
checkpoint reuses the previous install, theme and whole-package results.
