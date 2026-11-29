# Native Form assistive list rows and Selection

Owner #57, base merged PR416 `910b99e78`. This production component exposes
actual collection rows and Selection within the existing optional adapter.
The [contract](../decisions/FORM-ASSISTIVE-SELECTION-2026-11-29.md) records
ownership, index units and the unchanged256-object bound. Full #57 remains open;
#54 adoption gates remain unchanged, hardware #79/#222 flagged, #43/#80 parked.

## Result and implementation

An assistive client can discover list-item labels, inspect selected entries,
select/deselect children, clear or select all within native limits. Selecting
reveals/focuses the row through existing native helpers; deselect/clear preserve
focus/anchor/viewport. Native watch notifications use the ordinary path and no
selection operation activates an application command. Mutation is atomic on
refusal. Every successful callback refreshes the snapshot without recursively
dispatching bus requests. Selected membership changes emit one parent event.

Rows have monotonic snapshot-owned IDs, separate from startup control ordinals.
Same-generation selection/focus/scroll/scale retains identity. Generation/count
replacement retires old IDs; stale and hidden operations refuse. Copied bus
snapshots own no native Item pointers; X and authoritative state remain on the
UI thread. Object/identity overflow declines optional export once, with native
input preserved. All rows count toward256, including those offscreen: this does
not establish complete accessibility for large collections.

## Executed checkpoint

[Machine receipt](VERIFICATION-2026-11-29-FORM-ASSISTIVE-SELECTION.json) pins
12 executed source files, binaries, environment and30 captured artifact hashes.
Owned Ubuntu24.04 ARM64/Linuxkit6.12.76 lab, CPU2/RAM8GiB/pids512, existing GCC13
feature profile. Native-architecture ELF executes in Docker Desktop's Linux VM;
this is neither physical nor native-sanitizer qualification. No new packages,
VMs or unrelated resources were selected.

| Check | Result |
| --- | --- |
| Unchanged f31 baseline client | Expected failure: list n4 child count remains0 throughout3second discovery deadline. Failure retained. |
| Affected incremental build | Form + two existing policy targets pass (16 Ninja steps); retained legacy XWMHints/XSizeHints initializer warnings. |
| form-list policy | Pass: explicit/idempotent select/deselect, focus/reveal, clear/all, invalid and limit refusal/atomicity. |
| form-accessibility policy | Pass: row-ID replacement/stability/exhaustion, tree/Selection admission, existing Unicode/path tests and compiled disabled-adapter stubs. |
| Actual libatspi list client | Pass: three named rows including Café, selected states/queries/actions,15 native status samples, notification, stable IDs, replacement/stale/hidden refusal and remap. Form exits0, no forced kill. |
| Existing adapter client | All8 checks pass: names, Unicode/caret, actual X bounds, choice/event, command button, hidden/queued withdrawal and stale process refusal. |
| Assistive service absent | Pass: ordinary mapped keyboard command; no unavailable-service claim promoted to support. |
| Feature manual | Asciidoctor manpage generation passes without warnings; rendered setup, limits and recovery text inspected. |
| Repository/static | Foundation/links, working/staged whitespace and fixture Python compilation pass. Separate review gates integration. |

Current Form ELF SHA-256 is
`96743e042414d3da409b6dd61503bc95724cb8a8b81d0c22f42cb15370d92b43`;
unchanged baseline is `f31efd1ad8d72bbb8b9b75041560543dcb23d742f18bbe5de56a2646c694ac2c`.
Initial row IDs n6/n7/n8 become n9/n10/n11 on generation2 replacement.
Raw GetRole and GrabFocus calls to all three retired paths return UnknownObject;
native selection remains unchanged. No cached-name result substitutes for that.

The ordered async client batch starts selected[0], submits SelectChild(2),
DeselectSelectedChild(selected ordinal1), then NSelectedChildren before pumping
callbacks. Replies are true/true/1; the native bit packet confirms final[0].
This checks current subset semantics without asserting an unobserved server-turn
boundary. Source review verifies the non-dispatching immediate refresh.

Actual parent bounds [30,70,240,63] contain row rectangles [33,73,218,19],
[33,92,218,19], [33,111,218,19]. The selected-list screenshot was visually
inspected: three labels/rows and the existing input/button fit, including Café.
This checks the affected scene, not new theme/scale or full glyph coverage.
The optional Cache warning is expected; actual Accessible queries succeed.

## Review, reuse and limits

Pre-run separate review found missing parent SelectionChanged notification and
insufficient queued-call coverage. Both were corrected before the first current
native campaign. The baseline fixture version stops before the later queue
addition; its old archived hash is retained and no repeat was needed. Current
source hashes match exactly. No failed current run was discarded or retried.

Retain PR416 exact Flocale/scalar/grapheme-gap/process-cost and input-offset/scale
observations within their original scope. This changes no segmentation or shaping
engine; it does not erase the eight production grapheme gaps. PR413 input/IME
code is unchanged. The new common publisher has fresh ordinary adapter coverage.

Full disabled Form build/install, other five targets, enlarged/mixed-scale rows,
offscreen/large-collection client and accumulated theme coverage are pending at
the shared qualification checkpoint. Unit admission/ID exhaustion checks and source
review are not runtime oversize acceptance. Full #57 control inventory and other
modules remain open. Native Linux sanitizers and physical input/display remain
separate required qualification; no blanket matrix rerun was selected for this PR.

Artifacts are owned by this chat, cap30MiB and lab increment8GiB, reserve200GiB.
All30 guest files match the inventory;12 executed source files match the current
candidate. Preserve baseline/final binaries, raw failures, capture and stopped
container layer through review/support; no deletion or cleanup was selected.
