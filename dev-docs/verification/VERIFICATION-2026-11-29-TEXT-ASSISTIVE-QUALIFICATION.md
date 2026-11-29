# Timeout-client and text/assistive qualification

Owners #54 / #57; base merged PR413 `6439a2692`. This is a finite
qualification/evaluation checkpoint, without production dependency adoption.
Both full owners remain open. Physical #79/#222 remain flagged; #43/#80 parked.
The [machine record](VERIFICATION-2026-11-29-TEXT-ASSISTIVE-QUALIFICATION.json)
pins raw evidence, source/binary identities and all six profile dispositions.

## Direct client and production baseline

The actual private-bus AT-SPI client first invokes Apply as a positive control.
Under XGrabServer it renews a short timer, observes its command, then queues two
Apply calls before UnmapNotify can arrive. The unchanged pre-timer-hide binary
`c17e9b57` accepts both and emits two extra action commands (1→3). Final merged
`f31efd1a` refuses both, keeps action count1 and timer count1, then unmaps after
server release. Both replies occur while X map_state is2. This is post-timeout
queuing, not a pre-deadline backlog test. The expected baseline failure is kept.
No production code changed in this checkpoint.

The new eval-only C probe links configured production libfvwm3 and calls actual
Flocale width/clipped drawing. Frozen18-case observations at100/200 pass with
zero X errors. Original and scalar-deleted prefixes are models, not editor
results. Invalid UTF-8 widths are explicitly unavailable. The executed C hash
matches current source. A later driver-only cleanup exception correction leaves
the successful execution unchanged; its old executed hash remains in the receipt.
An added ASCII positive-ink assertion passes offline against retained values
1457/4277 at font heights20/40. These driver deltas do not rerun product drawing.

Actual Form InputHex/XTest editing separately passes16 printable valid cases,
rejects malformed/CRLF fixtures, and exits0. Eight final deletions differ from
grapheme expectations: combining, ZWJ, family, flag, modifier, Indic vowel,
Hangul jamo and edit-delete. These are implementation gaps, not passing
grapheme acceptance. The [index policy](../decisions/TEXT-INDEX-POLICY-2026-11-29.md)
records byte identity, current scalar positions and AT-SPI code-point offsets.

## Assistive Unicode and scale

Actual Text/Caret client queries cover `á👩‍💻🇺🇸z` (23bytes/8scalars/4clusters),
every scalar slice, offsets0..8 and refusal of -1/9. MonitorUI replay adopts
100→200→100 with acknowledged epochs1/2/3; input bounds are respectively
[97,30,172,35], [176,40,344,70], [97,30,172,35] actual pixels. Text, focus,
accessible path and native input XID survive; hidden focus/caret requests are
refused and remap recovers. The initial run omitted M_END_CONFIG_INFO and timed
out awaiting first adoption. One diagnosed fixture correction supplied that
boundary; only this failed profile was repeated. Both receipts are retained.
This exercises module protocol adoption, not physical monitor/core production.
These two new assistive branches do not assert cleanup exit and therefore do
not establish clean teardown; the actual Form workload separately records exit0.

Visual review of both exact Flocale atlases and Form100/200 captures found
readable Latin combining/Arabic/Hebrew, but missing-glyph boxes for emoji,
Indic/Jamo/fullwidth cases. Do not infer complete glyph or shaping coverage.
Raw PPM atlases and losslessly encoded viewer PNGs are retained locally.

## Process and dependency measurements

Eight retained candidates each have five alternating process samples, 500
iterations, fixed workload/font/width, with a small native fork/exec launcher.
All40 complete. Whole-child RSS and elapsed time include loader/output/teardown;
these different operations are not an equivalent-widget ranking. A32MiB
large-parent control reports direct peak51,396,608bytes versus isolated child
1,585,152bytes (launcher parent peak51,396,608). This diagnoses an inherited RSS
floor; old26,640,384byte observations remain historical, not rewritten.
Startup-only, idle wakeups, allocations and actual input latency remain unmeasured.

| Candidate | Median whole-child RSS bytes | Median whole-process seconds |
| --- | ---: | ---: |
| scalar | 3608576 | 0.000668875 |
| utf8proc | 3960832 | 0.006074583 |
| libgrapheme | 4030464 | 0.012167750 |
| x/text | 9793536 | 0.007796208 |
| scalar Xft model | 7954432 | 0.726491667 |
| direct HarfBuzz | 7753728 | 0.012211417 |
| PangoXft | 12591104 | 0.101952417 |
| PangoCairo | 13332480 | 0.104286458 |

The Debian collector preserves ELF NEEDED/resolved unique files, owner/version,
full and incremental specified package-root closures, build roots, observed
fonts and license copies. Installed-Size is whole-package KiB, not RAM. Runtime
ELF bytes range from scalar1926888 to PangoCairo17407704; x/text is static with
no dynamic files, not zero total cost. Libgrapheme's private prefix and libpng
have explicit unowned/install provenance limits. Meson/Python/Go SDK and full
build/install costs remain unmeasured. Package closures are complete only for
specified installed roots, not complete adoption costs. utf8proc SONAME/pkg-config
3.0.0 identifies package2.9.0-1build1, runtime2.9.0/Unicode15.1.0; it is not a
newer Unicode implementation. No security/backport claim follows from this audit.

## Support, reuse and remaining acceptance

Linux ARM64 Ubuntu24.04/Linuxkit6.12.76 executes native-architecture ELF in the
owned Docker VM, CPU2/RAM8GiB/pids512. This is neither physical nor native
sanitizer qualification. Linux AMD64, FreeBSD ARM64/AMD64 and OpenBSD ARM64/AMD64
new text/client checks are not run. Retained Linux image and FreeBSD backing
identities were audited; three unrelated QEMU processes were left untouched.
No new VM, download or package installation was selected. Earlier six-profile
module/drawing/package receipts retain their exact old scope, not these new tests.

Reuse PR413 direct IME10, Compose9/edit16/AT-SPI8 and PR410 unchanged theme/
absence evidence. No blanket rerun or per-PR matrix is justified by test/doc-only
changes. New probe native compilation and all selected combined/focused profiles
pass, with baseline/fixture failures preserved. Repository foundation, working/
staged whitespace and selected Python compilation pass. Separate review gates
integration. All308 guest files match the captured inventory; retained batch
uses19,414,842bytes under30MiB. The owned container is stopped (exited/false),
with its layer preserved. Retention cap30MiB, lab increment8GiB and host
reserve200GiB; preserve owned stopped lab and artifacts, no deletion selected.

#54 still needs a production grapheme editor and accepted shared measured runs,
wrapping/ellipsis/hit/fallback integration plus complete target/cost qualification.
#57 still needs dynamic row/Selection exposure and the full control/keyboard/
focus inventory, optional/disabled build/install and applicable support coverage.
Neither issue can close from these finite passes. No unrelated feature was pulled.
