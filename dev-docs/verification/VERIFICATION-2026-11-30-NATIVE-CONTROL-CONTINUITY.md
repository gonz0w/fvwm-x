# Native control continuity and clipboard metadata checkpoint

Owner #57, base merged PR420 `6b96eaee0`, branch
`codex/r1-native-control-continuity`. This delivers one related implementation
batch: native Choice keyboard focus, owned settings/browser focus policy,
shipped panel keyboard access, metadata-only clipboard management, and bounded
large Form assistive collections. Full #57 and #54 remain open.

## Behavior and bounds

Form Tab/Shift+Tab traverses Input/List/Choice in definition order. Space uses
native Choice toggle/radio semantics, with an explicit visible focus indicator.
Choice never owns composition; input reacquisition retains mapped/focused XIM
authority. Pointer hits preserve the painted scrolled input viewport. Settings
and browser private aliases adopt the existing core grab/release policy once;
later user overrides remain possible. Notifications retain their own policy.
Super+F6 enters the shipped bar; Escape returns to an eligible caller.

The new clipboard Form uses the existing typed metadata API. It lists numeric
item/type/length/pin metadata and supports paged inspection, exact-reference
pin/unpin/remove, confirmed clear and explicit blocked/unavailable states. Reads
and mutations use bounded async Controller work and fresh per-publication tokens.
No protected payload bytes, previews, restore, persistence, capture-default or
locker-provider changes are included. Its native fixture runs the actual C owner
behind a private typed session facade; it does not qualify installed sessionowner
lifecycle or a real trusted lock provider.

The optional bridge admits at most4096 rows plus256 other controls (4352 objects)
and2MiB copied strings per snapshot. Compact owned strings, ID indexes and child
adjacency replace fixed per-node text arrays. At most three immutable snapshots
are retained. A fourth distinct publication revokes optional export explicitly.
Diff plans preserve child-before-parent removals and parent-before-child adds;
32 outgoing messages/128 inspections and a5ms checked budget limit each service
turn; one callback or serialization step is not preempted. There is one
pending serialized message, a64KiB encoded-message limit and conservative256KiB
queue charge. Large GetChildren requests return explicit NotSupported; complete
ChildCount/GetChildAtIndex traversal remains available. Buttons retains its own
256-record/control bound and existing named-command profile exclusions.

## Executed evidence

[Machine-readable receipts](VERIFICATION-2026-11-30-NATIVE-CONTROL-CONTINUITY.json)
pin current source files, exact binaries, raw outcomes and retained inventory.
The reused owned Ubuntu24.04 ARM64 Linux environment runs under Docker/Linuxkit
on the ARM64 development host: native-architecture Linux binaries and real Xvfb,
not physical hardware or the separate native release sanitizer qualification.
The affected incremental enabled build uses session-dbus enabled and
text-graphemes disabled. No new dependency, platform API or install contract.

| Check | Observed result |
| --- | --- |
| Affected Form/Buttons/Go build | Pass after the recorded root Go startup-placement compile repair. |
| C Form accessibility/input and Buttons navigation policy | Three pass. |
| Ordinary real Form/Buttons assistive clients | Pass current eight-case Form profile and named Buttons profile. |
| Choice | Old Form fails native Tab-to-Choice; current native Tab/Shift+Tab/Space, radio/checkbox and assistive-focus observations pass. |
| Scrolled input pointer | Initial assembled candidate clicks at caret0 incorrectly; narrow pointer repair passes viewport hit and native insertion. |
| Large collection | All4096 indexed names/roles/indexes, bounded bulk refusal, consecutive normal actions, replacement,4096 ordered removals/adds and stale-path refusal pass; clean exit0. |
| Capacity | Exactly4352 objects exported,4353/257th-control export refused while native keyboard stays usable; row/scale boundary profile passes. |
| Clipboard | Actual C owner capture, metadata semantics, page/empty, pin/unpin/remove, retired token and stale ref refusal, clear cancel/confirm, lock/unavailable and caller return pass in Slate, Dune and enlarged Classic. |
| Browser | Names Filter/Files, real two-row readiness, native selection, Details/Jobs/file-role/folder-role focus/return, parent Close retirement and clean browser exit pass in all three themes. |
| Shipped bar | Super+F6, Tab, Return menu activation and Escape return pass in all three themes. |
| Go race | Browser and clipboard packages pass; controller passes after fixing only a new test's fake pending-work cancel invariant. |
| Backend ASan/UBSan | Actual separately linked backend passes copied arena/text ownership, exact/+1 limits, fourth-distinct refusal, reentrant revoke and teardown, pending messages and exact-once replies/actions/events. Transport pressure is injected through six GNU linker wrappers; real socket congestion is not claimed. |

Lead inspected the three clipboard, three browser and three panel captures,
plus the Choice capture: readable dark/light/enlarged text, labeled controls,
visible focus and no clipped clipboard action rows. Exact screenshots/configs
remain in the retained raw inventory. The browser Classic render uses legacy
gray module colors and enlarged text. No full language/font/hardware claim.

The backend test is reproducible with an existing configured enabled build:

```sh
sh tests/run_form_accessibility_backend.sh "$PWD" "$PWD/builddir-enabled" /tmp/new-backend-evidence
```

The script refuses an existing output directory and records compiler, source
hashes, build, sanitizer log and exit status. GNU linker fault seams are Linux
verification tooling, not a product/runtime dependency or cross-platform test.

## Preserved failures and bounded stopping

Large initial traversal succeeded, but three ordinary actions exhausted the
snapshot slots. Compact precomputed differences and call-pop backpressure fixed
that diagnosed product defect; the full affected confirmation passed. Clipboard
initial product layout placed Text and List on one Line; a dedicated Line fixed
the viewport contract and all three theme flows passed. Separate fixture setup
failures (GSettings discovery, libatspi process-global dead bus cache, discovery
racing Form replacement, missing debug log channel and wrong test/SDK working
directories) are retained with their narrow corrections. Direct action/refusal
assertions were not weakened. Review also caught same-key clear confirmation autorepeat; confirmation now uses F10, with repeated-F9 refusal checked in all three real theme flows. A transient null assistive child during replacement discovery was narrowly handled before this confirmation. A sanitizer automatic approval review timed out;
its single permitted retry executed and passed.

Two qualification paths remain stopped rather than retried without a diagnosis:

- Full settings menu: initial observation incorrectly assumed override_redirect;
  corrected mapping exposed physical menu continuation. The bounded End/Insert
  correction mapped one continuation but still did not open the expected Form.
  Direct keyboard settings entry/focus/Escape passes; the complete menu route is
  not accepted. No production menu change was made from this inconclusive driver.
- External IME: candidate `6ac6232b...` and unchanged retained Form `96743e04...`
  both stalled before FINISHED STARTUP with zero key observations and required
  forced cleanup. The original control file was nonexecutable; only an identical
  executable copy was made, with the original untouched. Current full IME is not
  a pass. PR420's ten-case historical result stays historical; startup cause and
  changed Choice/input integration need a separately diagnosed continuation.

## Remaining owner acceptance and reuse

Do not close #57 from this checkpoint. Resolve the two stopped paths, complete
one actual nested appearance Choice-to-Save/Cancel keyboard task, and observe
palette/overview/inspector names/roles/focus/selection/action through the real
assistive client. Map selected bar controls to the existing named-command profile;
Panel/Tray/swallowed/unnamed exclusions remain explicit, not silently passed.

Reuse prior generic stale/destroyed/absence, unchanged grapheme helper/Unicode17
and library six-target conformance, prior native preference save/cancel, palette,
overview and inspector keyboard/layout evidence at their original scope. They
are not fresh consumer assistive observations or current IME passes. The frozen
full #54 shaping/matching/adoption work remains separate. Follow WORKFLOW's
implementation/source versus feature/runtime versus release boundaries; no new
full six-target/install matrix is claimed or triggered by creating this PR.
Physical #79/#222 remain flagged and #43/#80 remain parked.

Raw evidence stays under the owner-controlled
`builddir/codex-2026-11-29/r1-ime-isolation/native-control-continuity` root.
The compact guest export is below11MiB; both archives, extracted copy and retained
source inputs fit60MiB. The owned container writable layer is561008640 bytes, RAM6GiB and CPU2;
local retained batch artifacts total39012KiB, with728000000KiB host free.
Builds/test executables and recovery inputs remain within the24GiB lab budget. Preserve distinct failures, source
archives and guest inputs; no cleanup or external artifact upload is selected.
Separate final source/evidence review and actual-author signed DCO/canonical-tree
checks gate source integration. Runtime gaps prevent full owner closure.

## Later completion — 2026-12-01

The [native control acceptance completion](VERIFICATION-2026-12-01-NATIVE-CONTROL-ACCEPTANCE.md) resolves the stopped
menu/provider paths and adds actual nested appearance and consumer assistive
observations. The outcomes above remain the original checkpoint record.
