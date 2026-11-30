# Optional Form grapheme editing

Owners #54/#57; source batch from PR419 `2f6f24129`. Select libgrapheme
3.0.0/Unicode17 for the **opt-in Form editing profile**. Keep
`text-graphemes=disabled` by default. The broader default/shared Unicode and
shaping adoption remains deferred; this option supplies a real integrated edit
path without replacing that unresolved release contract. All six supported
targets remain in scope; full Form target qualification is queued separately
from the narrow dependency checks below.

## Choice and cost boundary

Retain the frozen scalar/x/text/utf8proc/libgrapheme comparisons and exact
Flocale observations. x/text width tables and combining rendering are not a
segmentation service. A handwritten combining/ZWJ exception list would introduce
another incomplete engine. libgrapheme is selected for this narrow boundary
API; utf8proc normalization/folding is not needed to mutate literal field bytes.
Keep its wider evaluation and matching rules separate. No toolkit, shaping,
normalization, case-folding or filesystem-identity change is adopted here.

The retained source tar SHA-256 is
`32585af73dda62fbcc0fed14f199aa1bc988ad01dad0bfbd06cf175d9cf3d68c`.
It bundles Unicode data and C generators, builds offline with existing C99/POSIX
make tools, and uses ISC plus Unicode data licenses. Six profile builds/private
installs and character/UTF-8 tests pass. Plain nm cannot establish dynamic
symbol closure on the stripped Linux/FreeBSD libraries; OpenBSD reports memcpy,
which its passing linked test programs resolve through their existing C runtime.
A complete dynamic closure remains unqualified. The exact version pin prevents an unqualified Unicode table
upgrade; a different or missing version refuses an explicitly enabled build.

A private archive supplies one allocation-free bounded byte/scalar adapter.
Only Form links it and the optional dependency; libfvwm3/core and Buttons gain
no dependency. Disabled Form has no libgrapheme linkage. Private-prefix full and
incremental installed bytes are recorded together, not presented as whole-OS
or RAM costs. Existing toolchain cost is not zero total cost: it is an unchanged
build prerequisite. Repeated integrated startup/latency/RSS/idle/upgrade/package
costs on all targets remain required for broader #54 adoption and release; this
profile does not claim that gate passed. [Evidence](../verification/VERIFICATION-2026-11-29-FORM-GRAPHEME.md).

## Editing and index contract

Stored bytes and command substitutions remain literal. UTF-8 is validated
before bounded segmentation. Malformed values refuse grapheme mutation with
the existing diagnostic helper; no replacement or normalization is written.
The disabled profile and non-UTF-8 locales retain their existing paths.

Internal counts and AT-SPI Text offsets remain code points. The adapter translates
between byte and scalar boundaries, with explicit unavailable/invalid results
and initialized outputs. Left/Right uses strict previous/next cluster endpoints.
Backspace/Delete from an interior assistive caret removes its enclosing cluster.
Insertion from an interior caret follows that cluster; after a mutation joins
neighbors, the caret moves to the resulting cluster's end. Pointer placement
and viewport starts select cluster boundaries. Read-only fields still refuse
mutation. Control-k truncates from the enclosing cluster's beginning.

Ordinary paste segments insert atomically, preserving byte order even when a
ZWJ joins the old suffix. Existing tab/CR/LF/control-N field transitions and
malformed-input stopping remain. This is not inline preedit or a new layout
renderer. The separate locale query affects this feature only; legacy iconv,
Flocale and IME feature admission remain unchanged.

## Integration and remaining work

Actual Form resolves all eight recorded final-deletion gaps, with 80 native
movement/insertion/deletion checks, assistive interior-caret cases, real cut-buffer
paste and joined-flag deletion. Three themes, C locale, scale, disabled feature,
iconv-disabled and current external IME checks pass. A reproduced initial paste
ordering failure and its correction are retained. Shared measured shaping runs,
wrapping/ellipsis/hit testing, complete fallback/font loss, inline preedit,
remaining consumer/control coverage and full platform/install/release costs stay
with #54/#57. Physical #79/#222 remain flagged; #43/#80 stay parked.
