# Named native Buttons assistive controls

Owner #57, base PR418 `a48427a7a`. This batch implements a bounded optional
Buttons profile using the existing Form transport. The [contract](../decisions/BUTTONS-ASSISTIVE-CONTROLS-2026-11-29.md)
and [machine receipt](VERIFICATION-2026-11-29-BUTTONS-ASSISTIVE.json) bind the
implementation, executed sources, profile results and retained failures.
Full #54/#57 remain open; hardware #79/#222 flagged, #43/#80 parked.

## Delivered behavior

A private archive shares the existing snapshot/bus backend, retaining exported
prefixes. Form and Buttons link it explicitly; libfvwm3/core do not acquire its
D-Bus/thread dependency. The moved transport algorithms remain unchanged;
include/guard wording, generic ToolkitName and FRAME layer support are adapted.
The installed AT-SPI GI constants independently confirmed FRAME23 and BUTTON43.

Buttons exports valid primary Titles, including committed runtime Title updates,
for owned command leaves. It reports disabled availability, focus and actual
screen-pixel bounds, and invokes the current native button1/default command.
KeyboardNavigation0 refuses assistive focus without changing native legacy
behavior. Records retain identity during Title/Enabled/layout changes. No action
string becomes a name; hover/press decoration does not rename the control.
Panel, Tray, swallowed application and unnamed/icon-only controls are excluded.
No pressed/toggle interface or caller-focus-return repair is claimed.

Traversal admits at most254 startup slots/records including sparse/container
slots, plus application/frame. It never publishes an oversized partial profile.
Callbacks resolve current records and availability. All five owned withdrawals
revoke authority before the X request; teardown destroys the bridge before X and
keyboard cleanup. Geometry consumes only its own serial/resource-matched
expected BadWindow. Existing module/session/X budgets and ordering remain.

Pre-run review caught a potential indefinite-poll publication gap. A publish-only
refresh now runs before polling; request dispatch remains after native packet/
session commits. The actual native Tab check waits for the target's focused
signal by GLib pumping only, without a node query or module barrier waking the
server. It observed focused=1 on n3, then independently confirmed native status.

## Combined native checkpoint

Owned Ubuntu24.04 ARM64/Linuxkit6.12.76 VM, CPU2/RAM8GiB/pids512, retained GCC13,
core/MFL, SDK/fonts and providers. No download/new VM/unrelated resource change.
This is native-architecture Linux execution in Docker Desktop's VM, not physical
or native-sanitizer qualification. Enabled affected targets build in138 steps;
disabled Form/Buttons/policies in32. Existing fallthrough/initializer warnings
are retained in full logs, without a new production compiler error.

| Observation | Result |
| --- | --- |
| Baseline first attempt | Fixture setup failed to recognize an Echo that already existed after provenance JSON. Not a product/no-export result. Preserved. |
| Corrected baseline | Same pre-adapter ELF reaches setup but exports no Buttons application by the8-second deadline. Expected negative control; retained. |
| Slate Sans12, Dune Serif12, enlarged Classic Mono18 | Each passes8 actual-client groups: unsolicited native focus, native Return, names/roles/pixels, disabled refusal, exactly-once command, committed updates/identity, hide/remap and raw stale refusal. |
| Navigation off | Seven groups pass, including focus refusal and continued assistive action. |
| Assistive service absent | Ordinary native mouse/keyboard commands pass; missing launcher is not started. |
| Adapter disabled, launcher enabled | No export during bounded3-second observation; native mouse/keyboard commands pass. |
| Transient-panel module mode | Two ordered raw calls return true then false, one command before withdrawal; same-ID remap restores action. Stale raw calls refuse. |
| Shared Form client | Existing8 checks pass after the backend move. |
| Native Buttons regression | Existing10 groups pass: traversal, focus/pressed palettes, disabled/reenable, atomic rollback/update ownership, held keys, legacy behavior and unrelated-client no-grab/focus-theft. |
| Pure policy | Form accessibility, Buttons navigation and updates pass in both feature profiles:6 native executions. |
| Feature help/static | Manpage rendered without warnings and inspected; repository/link/whitespace/Python checks pass. Separate final review gates merge. |

All seven final Buttons mode results record core exit0 and native window
retirement. Bus retirement is observed for the five exported scenes; absent/
disabled scenes establish no export. Module exit code is explicitly unavailable: the core owns that
process, so the fixture is not its waitpid parent. Do not infer module exit0 from
window removal. Form/native-keyboard receipts retain their original observation
scope. Stale calls must fail promptly; a timeout is not accepted as refusal.
The transient test records client submission/reply ordering, not an unobserved
server UnmapNotify boundary. Synchronous placement is separately source-reviewed.

All three480×80 captures were inspected: primary titles, Café new, focus outline
and disabled label/cross fit and remain readable, including Mono18. This is an
isolated Buttons configuration, not whole-desktop theme or new scale acceptance.
Actual control cells match configured160×80 cells at native root coordinates.

Readelf/ldd show libdbus in enabled Form/Buttons only. Both disabled consumers and
the core have no direct/transitive libdbus loading. The new private archive is
listed in both build graphs; old Form backend copies retained in the lab are
not compiled. Final binary/source hashes are in the receipt, including the
baseline ELF7370a5fc and enabled Buttons03b15dfb.

## Failure correction, reuse and limits

The current core logs `CMD_Echo: {source provenance JSON} payload`. The initial
fixture required the legacy unannotated prefix. One diagnosed test-only correction
normalizes recognized version1 source metadata and still requires exact Echo
payloads. Unknown/malformed JSON is preserved. The actual first baseline barrier
is found after normalization; five focused parser cases pass. The existing
Buttons keyboard regression uses the same helper. No logger behavior or native
product action was changed to accommodate the test. Both source versions and
raw failures remain retained; the corrected baseline is the sole setup repeat.

Final review found that the initial live-refusal helper also accepted arbitrary
GLib errors. Those five exported-scene receipts remain preserved but do not
qualify live refusal. One focused helper correction requires typed boolean False
and fails transport errors. The five exported scenes were repeated once each:
all pass and record28 labeled bool/False responses, with no error accepted as a
refusal. Production is unchanged. The two no-export scenes, Form8, native
keyboard10, six policies, builds/linkage/manual and same-theme captures are
unaffected and reused. Final qualification uses the strict receipts; the machine
record keeps superseded results separately.


Reuse PR417/418 row/selection/scale/capacity and PR416 text/cost results within
unchanged paths. Form's transport has fresh ordinary-client coverage after the
shared-library move; no blanket matrix or unchanged text benchmark was repeated.
The optional archive adds no new dependency decision or text engine. #54 still
needs production grapheme/shared-layout integration and its adoption evidence.

Other controls, Panel/Tray/foreign subtrees, caller return, complete platform/
install/default-server, native sanitizer and physical acceptance remain open.
Buttons capacity refusal is source-bounded here; runtime sparse/overflow cases
and broader mixed-scale assistive qualification are not promoted to passes.

Batch argv/results are retained in run-checkpoint.py/checkpoint-results.json;
the five strict confirmations use run-strict.py/strict-results.json.
Standalone baseline/Slate invocations use the same new fixture with explicit
core/MFL/module/output paths (and optional capture); their full argv is not in
that batch record. Use fresh directories, `/usr/bin/python3` and
`PYTHONPATH=tests/live_x` in the provisioned lab. Profile flags and feature setup
are documented in the fixture help and generated FvwmButtons manual.

All165 guest artifact files and45 maintained executed inputs match captured
hashes. Retained output uses18,292,618bytes under30MiB before this small report;
build/lab increment8GiB and host reserve200GiB hold. The owned lab is stopped,
with feature builds, baseline/final binaries and prior assets preserved through
review/support. No cleanup/deletion was selected. Canonical signed source and
actual-author DCO verification precede ready merge.
