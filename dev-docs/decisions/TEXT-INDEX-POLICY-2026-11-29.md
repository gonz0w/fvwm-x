# Shared text and index policy: current contracts and adoption boundary

Owners TEXT-01 #54 / A11Y-01 #57. This checkpoint freezes the interpretation of
existing inputs/observations and the required index separation. It does not
adopt a Unicode/shaping library or claim production grapheme editing.

## Byte identity and projections

Filesystem paths and configuration files retain their original bytes. Search,
labels, font encoding conversion and safe display projections do not replace
identity. No NFC/NFKC or case-folding pass is authorized to rewrite a path,
configuration or command argument. FVWM configuration names/arguments stay usable.

`libs/font_text.h` decodes bounded UTF-8 scalar values: malformed bytes advance
individually and project U+FFFD; overlong encodings, surrogates and values above
U+10FFFF are malformed. This is encoding grammar, not a grapheme/property database.
Literal UTF-8 U+FFFD is distinct from a malformed single-byte replacement result.
Core-font projection and Flocale charset conversion retain their existing owners.

Form's InputHex entry rejects malformed UTF-8, NUL, C0/C1 controls and literals
longer than 1000 decoded bytes. Its ordinary quoted/paste/lookup paths retain their
own existing limits and control semantics; the hex limit is not a universal field
limit. `find_nth_UTF8_char` stops at malformed input and uses scalar boundaries.
The XIM commit admission limit is 4096 bytes. It rejects malformed/scalar controls
according to its existing single-line policy without normalizing committed text.

Existing Flocale legacy/fontset/iconv paths remain authoritative for legacy
encodings. This UTF-8 comparison does not qualify every legacy locale or replace
those conversions. Original identity bytes must not be routed through a display
replacement buffer when performing an operation.

## Distinct index domains

| Domain | Unit and contract |
| --- | --- |
| Identity, module payloads and stored UTF-8 | Bytes, bounded by the owning transport/storage entry point. |
| Current Form edit cursor/count | Unicode scalar positions; never byte lengths or guaranteed user-perceived characters. |
| Required future grapheme editing | Extended grapheme boundaries from a selected/pinned algorithm; translate to byte positions before mutation. This is still missing production code. |
| Shaping/layout run | Backend cluster and measured pixel positions. A cluster/glyph/caret is not automatically a grapheme or scalar. |
| AT-SPI Text | Unicode character/code-point offsets into exported text, including combining marks, ZWJ and regional indicators individually. Keep conversion when editor indices change. |
| X11/EWMH/ICCCM and accessible bounds | Actual pixels. Scaling applies to FVWM-owned layout, not arbitrary client pixels. |

The shared assistive sample `á👩‍💻🇺🇸z` has 23 UTF-8 bytes, eight code points and
four v1-workload grapheme clusters. Successful Text slices/carets at all code-point
positions are valid API observations even when those positions are inside a
cluster. Future grapheme navigation must not silently change the AT-SPI units.

## Version and matching facts

Production has no selected shared Unicode boundary database today. The candidate
facts remain separate: utf8proc runtime 2.9.0 reports Unicode 15.1.0, while this
installation's pkg-config/SONAME reports 3.0.0; libgrapheme 3.0.0 reports Unicode
17.0.0. Vendored Go x/text v0.9.0 width reports its compiled table version.
Pango/HarfBuzz library versions are recorded; unobserved Unicode table versions
are not inferred from them. No table upgrade or shared-version adoption occurs.

Matching currently differs by consumer. Collection/inspector filtering uses
Go `strings.ToLower` plus substring matching, without canonical normalization.
The desktop worker has an explicit full-fold override table labeled Unicode
16.0.0 plus Go's compiled lowercase tables. Width folding in the x/text prototype
is not NFC, full case folding or pixel measurement. These existing behaviors are
not one qualified matching engine; consolidation remains part of #54.

Before adopting a shared engine, record its Unicode data/version on all support
profiles, malformed-input behavior, output expansion limits and failure policy.
Normalize/fold only bounded matching projections; preserve literal identity and
reject an over-limit expansion atomically. No unbounded normalization allocation,
partial identity replacement or toolkit default is implied by this document.

## Scope and remaining decisions

The frozen 18-case comparison is source-bound. Current scalar editing differs
from grapheme deletion in eight actual Form cases; drawing missing-glyph boxes
is not successful font coverage. An exact Flocale bridge now calls production
width/drawing, while the earlier scalar-Xft model remains separately named.
Neither that bridge nor direct HarfBuzz is a complete layout/edit implementation.

Production grapheme editing, shared measured runs, wrapping/ellipsis/hit testing,
full fallback/font-loss behavior and cross-profile adoption remain open. The
optional adapter now extends startup-owned controls with
[snapshot-owned collection rows and Selection](FORM-ASSISTIVE-SELECTION-2026-11-29.md)
within its existing object bound. The [keyboard inventory](R1-NATIVE-KEYBOARD-INVENTORY-2026-11-29.md)
retains missing surfaces and focus-return observations. A passing component
checkpoint cannot close either frozen owner contract.
