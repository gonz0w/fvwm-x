# Named Buttons controls and the shared optional adapter

Owner A11Y-01 #57, selected from PR418. The user discovers a named native command
button, identifies availability/focus and invokes its current native command.
This is an additional optional profile, not complete desktop accessibility.

Share the existing bounded Form transport/snapshot implementation in a private
archive defined after optional dependency discovery. Preserve exported function
prefixes instead of renaming the API. Form and Buttons explicitly link it;
libfvwm3, the core and default disabled profile acquire no D-Bus dependency.
The bootstrap worker owns no UI/X state. UI-thread callbacks resolve current
records and dispatch the existing native action, never a saved command string.

Names are the primary configured Title, including committed runtime Title
updates. Hover/press decorations do not rename the semantic action. Never derive
a name from command text. The first profile exports valid named command leaves,
including disabled leaves with truthful unavailable state. It excludes Panel,
Tray, swallowed application subtrees and unnamed/icon-only controls. Their
native input remains unchanged; their assistive integration remains open.

Native Buttons records live until module teardown, so startup traversal identity
can remain stable through Title/Enabled/layout changes. Bound records, sparse
slots, traversal and exported nodes; an oversized tree declines optional export
rather than scanning unbounded sparse grids or publishing a truncated profile.
Names use the existing 1024-byte UTF-8 admission. No configuration migration,
mandatory toolkit or new normalization/shaping engine is selected.

Action and focus use narrow existing keyboard helpers. Honor KeyboardNavigation's
default-off focus contract; disabled/hidden controls refuse. Revoke callbacks
synchronously before owned withdrawals. Publish after complete native updates and
refresh after callbacks without recursive dispatch. Preserve X/module/session
budgets and ordering; optional service failures cannot terminate ordinary input.
Window coordinate requests retain their reply barrier and consume only their own
serial/resource-matched expected BadWindow. Teardown retires the bridge before X
and native controls are cleaned up.

Acceptance is actual-client names/roles/states/actions/bounds, independent native
commands and focus status, supported committed Title/Enabled updates, native
mouse/keyboard regression, hidden/remap/stale refusal and service/feature absence.
ChangeButton does not replace Action; no new directive is inferred. Core-owned
module exit status is unavailable to the fixture parent; record native window/
bus retirement and core exit separately. Both optional/default builds and shared
Form regressions qualify the new archive. Reuse unchanged text/row/cost evidence.

Full #54/#57, other controls, caller focus return, all-target/install/sanitizer and
physical qualification remain open. Hardware #79/#222 stay flagged; #43/#80 parked.
