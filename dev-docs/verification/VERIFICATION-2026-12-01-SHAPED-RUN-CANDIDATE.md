# Retained PangoXft shaping-run candidate

Owner #54; base merged PR423 `927589ad2`, branch `codex/r1-text-run-adoption`.
This evaluation extends the layout-only comparison with actual Xft paint and
programmatic edits using the same retained PangoLayout. It changes no production
source, Meson dependency, installed feature, configuration or rendering default.
#57 stays closed. Hardware #79/#222 stays flagged; #43/#80 stays parked.

## Question and implementation

The previous aggregate Pango prototype destroyed its layout after measurement.
The new `shaped_run` object retains literal UTF-8 bytes, scalar-byte offsets and
one layout. Its measurement, natural/wrapped/ellipsized drawing, cursor/hit and
edit operations use that layout. Font selection/bidi/script/shaping/fallback
remain Pango services. Application code still owns input limits, literal edits,
index translation, clipping, scene/resource lifetime and failure policy.
Production code removed: zero. There is no claim of a smaller production engine
or adoption cost saving from prototype line counts.

A source review caught post-edit caret offsets inside clusters newly joined by
insertion or deletion. Both operations now advance to a legal resulting cursor
position, preserving literal bytes. Independent combining-insert and RI-delete
oracles cover the repair. This was found before native execution, not an executed
red/green reproduction. Original review context remains in the work record.

Pango returns a byte index and a trailing **character** count; checked translation
keeps those domains separate. Visual movement retains strong cursor affinity and
backend off-layout sentinels. Canonical strong/weak caret rectangles are recorded
separately from the line/x position carrying raw index/trailing line affinity.
The candidate does not derive bidi positions from monotonic logical prefixes.

## Executed checkpoint

The [machine receipt](VERIFICATION-2026-12-01-SHAPED-RUN-CANDIDATE.json) pins
commands, sources, binaries, dependency closure, atlas hashes and original/final
outcomes. The reused owned Ubuntu24.04 ARM64 container runs native-architecture
ELF under Docker/Linuxkit on macOS ARM64, with real Xvfb. Compiler GCC13.3.0;
PangoXft/PangoFT2 1.52.1, Xft2.3.6, X11 1.8.7 and Fontconfig2.15.0.

| Check | Observed result |
| --- | --- |
| Affected standalone builds | Pass with C11/Wall/Wextra/Werror, existing packages only. |
| Frozen workload | All18 cases checked;17 valid layouts drawn, malformed bytes rejected. All finite expected cursor-byte boundaries match. |
| Literal edits | All8 exact byte outcomes and contextual caret3/8 oracles pass. |
| Cursor/hit and bidi | ASCII positive; e+acute right-half hit returns raw index0/trailing2/resolved byte3; Hebrew internal caret ordering and a logical-byte decrease in visual Right traversal pass at16/32px. |
| Wrap/ellipsis | Same retained layout is used for natural/wrap/ellipsis paint; long case has multiple lines and actual end ellipsis. |
| Negative admission | Malformed/NUL/control/oversize and invalid cursor refused; failed replacement/insertion preserves original bytes and cursor. |
| Final capture | Dark/light16px and classic32px (200%) pass exact PPM dimensions/length/background/nonblank checks; zero X errors and clean teardown. |
| Scoped ASan/UBSan | One dark profile passes with leak detection and halt-on-error enabled; actual pre-mask-fix source is pinned. Run/edit/index ownership is unchanged by the later export-mask correction. Dependencies are unsanitized; this is not native product release qualification. |
| Local static | Repository check/lint, Python compile/help and separate source review pass. |

Initial geometry/operation assertions passed, but inspection found all-black
PPMs: XGetImage of a Pixmap supplied zero RGB masks. Those outputs remain failed
visual evidence even though their command status is passed. A specifically
diagnosed correction uses the matching default TrueColor visual masks and checks
depth. New independent RGB assertions would reject the black exports. The one
affected three-scene confirmation passes with masks[16711680,65280,255].
Earlier independent review also strengthened weak non-ASCII/bidi assertions;
initial source/receipts are retained rather than relabeled as final coverage.

Lead inspected all three corrected lossless PNG views against their retained
PPMs: Latin combining marks, Arabic joining and mixed Hebrew/Latin are readable;
the wrap/ellipsis columns differ as expected. Unknown glyph boxes remain for
emoji ZWJ/family/flags/modifiers, Indic vowel, Hangul jamo, edit-insert emoji and
fullwidth text, consistently recorded in JSON. This does not establish full
font coverage. Atlas columns are natural/wrapped/ellipsized for the first18
workload rows, then before/after for eight edit rows.

The final candidate executable is158,328bytes, SHA256
`dbe41ee137258ae2c0f372217486a780603418decd26d0c88acb527dbaa040f8`.
Its36 resolved dynamic files total14,544,592bytes. This is resolved ELF file cost,
not installed package size, incremental RAM or a full dependency adoption cost.
The only selected font file is DejaVuSans.ttf; its retained bytes and SHA256
are pinned in the machine receipt. No production code is removed or linked
differently. Per-operation monotonic
samples are diagnostic observations only, with no repeated performance ranking.

Scenes use candidate colors/font sizes, not a freshly executed shipped Desktop
configuration. The frozen18-case workload and eight independent literal-byte edit
oracles include combining text, ZWJ, flags, mixed bidi and contextual joins.
The edits invoke candidate APIs programmatically; no native user key/pointer or
Form/XIM acceptance is claimed. Wrapped long text is intentionally clipped in the
fixed atlas, and full-paragraph visibility is not asserted.

## Reuse and limits

Production Flocale18×2, optional libgrapheme/Form editing, external IME and
AT-SPI control acceptance remain unchanged and reusable at their exact scopes.
See the [prior text qualification](VERIFICATION-2026-11-29-TEXT-ASSISTIVE-QUALIFICATION.md),
[Form grapheme qualification](VERIFICATION-2026-11-29-FORM-GRAPHEME.md) and
[native control completion](VERIFICATION-2026-12-01-NATIVE-CONTROL-ACCEPTANCE.md).
No full Form, desktop theme, six-target or release matrix was repeated solely
for this isolated candidate.

| Profile | New retained-layout candidate disposition |
| --- | --- |
| Linux ARM64 Ubuntu24.04 / Linuxkit on macOS ARM64 | Pass the selected owned Xvfb candidate checkpoint above. Not physical or separate native product sanitizer qualification. |
| Linux AMD64 | Not run; earlier comparisons retain their exact scope. |
| FreeBSD AMD64/ARM64 | Not run; no candidate support acceptance inferred. |
| OpenBSD AMD64/ARM64 | Not run; no candidate support acceptance inferred. |

Earlier five-sample measurements and Linux package closures remain useful inputs,
but their operations differ from this paint/edit workload. This batch establishes
no comparable startup/latency/CPU/RSS/idle ranking. Complete compiler/build,
transitive runtime/install, package/upgrade and all-target costs remain #54 work.
The candidate uses already provisioned PangoXft/PangoFT2/X11/Fontconfig development
packages; no package installation or download is selected.

Production shaping adoption remains deferred. The [decision boundary](../decisions/SHAPED-RUN-CANDIDATE-2026-12-01.md)
explains why the next optional consumer pilot needs its own scoped platform,
lifetime, legacy/disabled fallback and actual editable/input acceptance. Missing
glyphs do not count as font coverage; Pango cursor boundaries do not establish
Unicode17 conformance. Full matching/version/default and text/icon/font-loss
contracts remain open. No issue closes from this candidate alone.

## Retention and integration

Owner evidence root: `builddir/codex-2026-11-29/r1-ime-isolation/shaping-run`;
guest root `/tmp/shaping-run`. Evidence budget80MiB, candidate build256MiB,
lab increment2GiB and host reserve200GiB. Keep source-bound failure/final evidence
and rebuildable inputs. No cleanup is authorized. All37 raw files (64,217,813 bytes) were exported and SHA256-verified;
corrected PNG viewer copies are additional lossless artifacts. The owned
lab was stopped after this export; its writable layer is788,619,264bytes. Separate final review and signed Cam author/DCO with exact
canonical head/tree verification gate integration.
