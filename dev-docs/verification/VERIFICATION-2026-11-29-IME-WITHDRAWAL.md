# IME withdrawal comparison: correction remains held

Owners #54/#57; base PR411 `b37bb430b`. The user explicitly selected a fresh
bounded hide/remap investigation. Ready scope is the withdrawal-only fixture
and evidence. Production remains unchanged. The signed attempted correction is
retained on `codex/r1-ime-withdrawal` at `8c415240a`; do not merge it as qualified.

One matched campaign used the existing Linux ARM64 lab and retained binaries:
unchanged merged-main Form `7bfa0aa7` and the prior held Form `47c7f720`.
`form_ime_isolation_live.py --module BINARY --shim SHIM --withdraw-only
--artifacts-dir NEW_DIRECTORY` exercises ASCII control, restart acknowledgement,
Hangul pending input, hide, remap, refocus and exact final `['z', '']` bytes.
It avoids requiring the baseline to pass Hangul Return commit first. Key cadence
is 150 ms and pending input settles for 250 ms. Provider deactivation and F12
observation remain part of this workflow; cancellation mechanism is not isolated.
Use the compile/prerequisite recipe in the preceding
[isolation report](VERIFICATION-2026-11-29-IME-ISOLATION.md).

| Run | Result |
| --- | --- |
| Unchanged baseline | Passed focused withdrawal and final bytes. |
| Prior held correction | Failed remap; forced kill. |
| Lifecycle-order correction, traced focused withdrawal | Passed. |
| Same correction, full uninstrumented sequence | Failed remap again; forced kill. |

The held trace identifies the waiting public API: reset records 85/86 returned;
UnmapNotify filtering 87/88 returned False; reset 89/90 returned; record 91 entered
XUnsetICFocus and did not return. Thus this instance stalls in focus withdrawal,
not either reset. Source inspection shows XUnsetICFocus can call
BrokenSyncWithServer/XGetICValues and wait for a protocol response. It does not
prove why the baseline and held runs differ. An unfiltered frame UnmapNotify
appears a no-op in the inspected Xlib source; do not claim filter flag corruption.

The one correction retained key/release/ClientMessage filter-first dispatch and
restored lifecycle filter-last ordering. It compiled incrementally with fresh
source timestamps; the native input policy passed. Focused tracing passed, but
the full clean run still failed at remap. The full run had no shim; its exact
waiting call is unproved. This is insufficient repair evidence. No further retry
was made after the recorded correction/confirmation limit. A subsequent plan
needs protocol progress diagnostics that explain the full-sequence divergence.

Reuse the prior Compose 9, editable 16 and actual AT-SPI 8 passes only for their
recorded held source; they are not refreshed final-candidate qualification.
PR410 comparison/theme/service-absence evidence remains valid for unchanged
production. No full matrix, new package, VM or physical-device run occurred.
Long input/provider-loss scenes after the failing hide were not reached.
All #54/#57 frozen acceptance remains open. Physical #79/#222 stay flagged;
#43/#80 stay parked.

Raw logs, exact executable and source inputs are retained under the owning
ignored `builddir/codex-2026-11-29/r1-ime-isolation/withdrawal`; the
[machine record](VERIFICATION-2026-11-29-IME-WITHDRAWAL.json) pins every result
and captured file. The owned lab is stopped and retained; previous evidence,
branches, baseline image, BSD child/backing chain and other resources are held.
Repository, whitespace and driver syntax checks accompany the diagnostics-only
integration. Separate read-only review is required; it is not runtime acceptance.
