# Form grapheme editing and assistive caret checkpoint

Owners #54/#57. Base PR419 `2f6f24129`; branch
`codex/r1-grapheme-editing`. This is one five-story batch: narrow dependency
qualification, shared boundary/index adapter, coherent native editing, assistive
interoperability and combined acceptance. [Decision](../decisions/FORM-GRAPHEME-EDITING-2026-11-29.md)
defines the opt-in/default and adoption boundary. Full owners remain open.
[Machine receipt](VERIFICATION-2026-11-29-FORM-GRAPHEME.json) pins the source,
binaries, commands and raw evidence.

## Observed behavior

The unchanged Form baseline fails the new grapheme expectation on combining
text, preserving a base character after deleting its mark. Initial enabled Form
passes all16 valid final-deletion cases and80 movement/delete/insertion cases,
resolving the eight previously observed differences: combining, ZWJ, family,
flag, modifier, Indic vowel, Hangul jamo and edit-delete.

Separate review identified a real joining-paste bug in the first implementation.
The actual cut-buffer/XTest middle-click client reproduces `woman + ZWJ+x +
laptop` becoming `woman-ZWJ-laptop + x`; expected literal order is
`woman-ZWJ-x-laptop`. It exits cleanly; this is a product assertion, not setup
failure. Atomic ordinary paste segments fix the ordering. The same focused
client passes the corrected bytes/caret and Delete/Backspace joining regional
indicators, including a caret moved to the joined cluster's end.

Review also identified that an iconv-dependent locale gate would silently skip
this feature in an enabled/no-iconv build. The final independent query uses a
new grapheme-only flag, preserving legacy Flocale/IME admission. The actual
no-iconv enabled profile passes16+80 native cases. No repeated unexplained
failure occurred; original failures/source/binaries remain retained.

## Combined Linux checkpoint

Linux ARM64 Ubuntu24.04 on Linuxkit6.12.76 executes native-architecture binaries
in the owned Docker VM. CPU2, RAM6GiB during overlap with one2GiB guest,
pids512. This is not physical hardware or full native-Linux release sanitizer
qualification. Source sync/configure/build were serialized per build directory;
source remained frozen while the combined run and separate profile build ran.

| Check | Actual outcome |
| --- | --- |
| Enabled build | Initial122 and corrected122 Ninja steps; affected Form and three policy targets pass. |
| Disabled build | 122 steps; three policies,16 actual scalar-edit cases and no libgrapheme/libdbus linkage pass. |
| Enabled/no-iconv | 119 steps; two policies and actual16+80 grapheme cases pass; libgrapheme present, libdbus absent. |
| Final native editing | 16 final deletions,80 movement/delete/insertion cases, two InputHex refusals and clean exit0. |
| C locale | 16 original scalar expectations and clean exit0; UTF-8 feature does not change this path. |
| Actual assistive/native | Three themes each pass seven groups: exact code-point carets, interior native movement/deletion/insertion, readonly, pointer endpoints, strict invalid/hidden Boolean-False refusal and remap. Each exits0. |
| Focused correction | Actual joining cut-buffer paste plus Delete/Backspace RI merges pass. |
| Existing assistive/scale | Ordinary eight groups and Unicode/100→200→100 seven groups pass. Scale profile retains its original cleanup observation scope. |
| External IME | Current uninstrumented ten-case acceptance passes with clean Form exit0; no inline-preedit claim. |
| Scoped adapter sanitizer | ASan/UBSan boundary/index unit passes, including malformed/limit cases; library itself is not instrumented. This does not clear the release sanitizer gate. |
| Documentation/static | Form manpage renders without warnings; feature instructions inspected. Repository/lint/whitespace and selected Python syntax pass; separate final review gates merge. |

The enabled ELF is `f0f2f834b5064c00d281b1ea61c4ae92692b50ba5097e83b18334c947fb88789`
(2,063,448bytes). Baseline `aad61168` is2,047,656bytes; this delta is not
incremental RSS. Exact initial/disabled/no-iconv hashes and ELF closure are in
the receipt. Library linkage is isolated to Form, not common/core/Buttons.

Slate, Dune and enlarged Classic captures were inspected. Labels, controls and
carets fit; enlarged text remains readable. Existing emoji/flag missing-glyph
boxes and Classic combining presentation remain visible. Segmentation success
is not successful shaping or font coverage. No paint or font-stack replacement
was made to conceal these gaps.

## Six-target narrow dependency results

All use the same retained3.0.0 source/Unicode17 data. Each builds and privately
installs offline, runs766 character conformance cases,5 code-point/7 UTF-8
character units,27 decode and6 encode units. Plain nm reports no regular symbols
on stripped Linux/FreeBSD libraries, so dynamic-symbol closure is unavailable
from those scans. OpenBSD reports memcpy; its passing linked test programs use
the existing C runtime. The source links with -nostdlib, but this alone is not
complete dynamic/transitive runtime evidence. That closure remains pending. No
new compiler/language, toolkit, package download or system install is introduced
by the recipe.

| Profile | Complete private installed regular bytes |
| --- | ---: |
| Linux ARM64 | 977248 |
| Linux AMD64 | 949168 |
| FreeBSD15.1 ARM64 | 944278 |
| FreeBSD15.1 AMD64 | 942926 |
| OpenBSD8.0 ARM64 | 973170 |
| OpenBSD8.0 AMD64 | 963354 |

These totals include static/shared libraries, header, pkg-config metadata and
manuals; full equals incremental for this new private prefix. They are not
complete OS/toolchain bytes, per-process RAM or package-manager availability.
The source includes its generators/data; existing C99 compiler/POSIX tools
remain explicit prerequisites. Installed files, tools, source/data and licenses
are pinned in raw receipts. Linux ARM's first metadata lookup omitted its private
pkg-config path; its nonrequired failed lookup is retained, while the installed
pc/source version and later Form dependency resolution establish3.0.0. The exact
executed recipe is retained separately from the corrected lookup recipe.

Linux AMD64 uses Docker userspace CPU emulation; BSD AMD64 uses QEMU TCG.
BSD ARM64 uses HVF. These are target execution, not physical/native-CPU claims.
FreeBSD checks use private children with guarded unchanged backing chains.
OpenBSD warm jobs had retired their rotated job identities; fresh copies of
retained pristine8.0 media used existing bootstrap credentials and strict existing
host pins, with no credential/trust mutation. All four owned VMs exit0. The
Linux environments are stopped; unrelated VMs and resources were untouched.

## Reuse, retention and remaining acceptance

Retain PR416 exact Flocale/candidate/process comparisons and previous byte/index
policy; they keep their original source/operation scope. This run refreshes
changed Form input, actual caret, scale, ordinary assistive and external IME
paths. Unchanged Buttons, row/capacity/Selection and service-absence evidence is
reused; no full matrix is rerun merely for a PR. New library target checks do
not qualify the new Form editing implementation on all six targets.

All106 final guest artifacts and18 maintained changed inputs verify against
host pins. Compact evidence occupies about11MiB under60MiB, excluding private
VM disks under the16GiB lab increment. Preserve baseline/initial/final binaries,
failures, scripts, pinned input references, images and stopped labs through
review/support; no deletion selected. Raw root is
`builddir/codex-2026-11-29/r1-ime-isolation/grapheme-editing`.

Default/shared grapheme adoption and shaping/layout, matching/version integration,
font loss, long composed input, remaining selected controls/focus return,
complete Form support/install/default-server and integrated cross-target costs
remain open. #13 advisory/vendor work and #216 named icon-font runs are also
not closure-ready and were not pulled into this batch. No artificial child
issues were created for closure counts. Full #54/#57 remain open, hardware
#79/#222 flagged, #43/#80 parked.
