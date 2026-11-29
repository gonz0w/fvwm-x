# R1 optional Form accessibility and shared text comparison

This component advances #54 and #57 from merged PR409 `ac0ce66de`.
Both issues remain open. The [checkpoint decision](../decisions/TEXT-ASSISTIVE-CHECKPOINT-2026-11-29.md)
separates ready integration from the held IME work and deferred library choices.
The [machine receipt](VERIFICATION-2026-11-29-R1-TEXT-ASSISTIVE.json)
binds source, binaries, commands, outcomes and canonical artifacts.

## Ready native adapter

The optional session-dbus profile exports supported Form semantics over AT-SPI.
One bootstrap thread owns only transport startup; all controls, queries and
actions belong to the existing module thread. Ordinary input works when the
service is absent. There is no new mandatory toolkit or runtime service.

| Check | Actual result |
| --- | --- |
| Linux ARM64 optional Form build | Passed; final ELF SHA-256 `7bfa0aa703deaefb78c5b1dbeaf4befa2541d8ceb52838c0741be00be0bc826c` |
| Form input, font-text and accessibility policies | Three native checks passed |
| PR409 local Compose | Nine cases passed with the ready adapter |
| Editable/read-only input | 16 continuity and three read-only checks passed |
| Actual libatspi client | Names/roles, UTF-8 text/caret, actual X child bounds, choice action/state event, native button action, hidden refusal and stale-process refusal passed |
| Queued quit actions | Two asynchronous calls returned true then false; exactly one configured quit command executed |
| Three native configurations | Slate Sans, Dune Serif and enlarged Classic Mono passed the client scene; all label/button/input fonts were selected together |
| Assistive service absent | Keyboard action passed; no accessibility launcher was activated |
| Disabled adapter | Stub object and Form link passed with libdbus removed; this is not a complete disabled-feature Meson/install qualification |
| Early FreeBSD ARM64 | Optional Form configured/linked and three native policies passed; QEMU exited 0 and all parent identities remained unchanged |

The early FreeBSD source predates the final request-specific coordinate-error
handling in two C files and the UI header. Those final paths compiled and passed
the affected client check on Linux. The receipt names that delta; it does not
promote the early build to exact final-source or six-target qualification.
No fresh BSD X, installed profile or native release sanitizer result is claimed.

The lead inspected all three final captures: labels, input, caret, check box and
buttons fit and remain readable, including the enlarged configuration. This is
an isolated Form scene, not complete desktop, assistive-toolkit or WCAG coverage.
Earlier scale/browser/module evidence remains scoped to its accepted sources.
The final request-error correction does not change normal layout or theme input;
its affected Linux client pass supplements the unchanged three scenes.

Three one-second Form idle observations had one thread after bootstrap, no
change in user/system CPU ticks and no voluntary-switch increment. Initial
all-fonts observations retained approximately 7.8–8.1 MiB RSS per process;
these are short profile observations, not incremental library memory or a
whole-desktop performance budget. The inherited whole-WM performance comparison
remains due at the combined candidate checkpoint; this component does not reset it.

The bulk Cache interface is explicitly unsupported. Libatspi reports that fact
and successfully queries Accessible objects directly. Dynamic collection rows,
Selection, text replacement and full text geometry remain outside this profile.

## Text candidates: measured prototypes, no production adoption

Eight separate executables consumed the same 18-case exact-byte workload, five
alternating process samples each, with 500 iterations per sample. All available
boundary/normalization assertions passed. The final harness validator passed
all eight backends, including bounded CLI rejection. Malformed bytes, unavailable
operations, missing glyphs and actual selected font files remain explicit.

Linux ARM64 / Ubuntu 24.04 used utf8proc runtime 2.9.0 / Unicode 15.1.0,
libgrapheme 3.0.0 / Unicode 17.0.0, HarfBuzz 8.3.0, Pango 1.52.1,
Xft 2.3.6 and FriBidi 1.0.13. Utf8proc's pkg-config metadata reports 3.0.0;
the runtime result takes precedence. Go uses the existing vendored x/text width
consumer, not a new normalization or grapheme package. The source release of
libgrapheme was checked against its upstream SHA-256 before building privately.

| Prototype | CPU ms median (range), entire workload | Executable bytes | Runtime closure file bytes |
| --- | ---: | ---: | ---: |
| Project scalar decoder | 0.280 (0.265–0.293) | 72008 | 1926888 |
| utf8proc | 6.078 (5.773–6.347) | 72408 | 2321920 |
| libgrapheme | 12.853 (11.656–13.406) | 72200 | 2389200 |
| Existing x/text width | 7.060 (6.611–7.509) | 3829407 | 0, static ELF |
| Scalar Xft/FriBidi model | 799.541 (737.981–830.311) | 72960 | 6963136 |
| Direct HarfBuzz | 9.216 (8.297–9.435) | 73312 | 7989816 |
| PangoXft | 109.818 (96.997–114.450) | 73912 | 14544592 |
| PangoCairo | 107.084 (101.202–111.048) | 73792 | 16720400 |

**These are different supported operations, not equivalent-widget rankings.**
The Xft model omits production Flocale preprocessing/cache behavior and private
FBidi shaping. Direct HarfBuzz has no fallback/itemization/wrap/hit engine.
Pango performs additional layout operations. None of the shaping prototypes
renders or edits a native widget. Missing emoji/script glyphs remain visible
in results; they are not certified font fallback or appearance passes.

All getrusage peak-RSS samples reported the identical 26,640,384 bytes. That
observation is uninformative for incremental memory or candidate ranking;
a launch-floor effect is a hypothesis, not an established cause. Loaded ELF
paths, direct dependencies, static flags, package versions and file sizes are
retained, but they are not complete build/install costs or shared physical RAM.
No zero-cost claim follows from an SVG dependency already being installed.

**Disposition: defer production Unicode and shaping adoption.** Five other
support profiles, complete costs, an exact production baseline and integrated
runs/editing remain unperformed. A metadata field in the raw collector calls
those profiles unavailable; their actual status is not run in this bounded
campaign, not a demonstrated missing executor. Neither #54 evaluation closes.

## Failures, corrections and held work

- An obsolete `MyName` link reference was replaced by the existing module name.
- Direct X11/Fontconfig linkage was added to the isolated comparison executables.
  A validator assertion requiring a font for a zero-glyph CRLF layout was
  corrected; exact boundary expectations were retained. The original failure
  and final eight-backend pass both remain in canonical evidence.
- The first assistive fixture used ambiguous GI interface methods, then a venv
  interpreter without system GI. Explicit Atspi interface calls and the system
  interpreter produced the actual passes. These setup failures are not product
  or missing-provider results.
- Separate source review found queued quit actions could execute twice before
  UnmapNotify. Action authority is now revoked before withdrawal; the actual
  pipelined regression passes. The held IME source also received preedit-scroll
  and teardown review corrections; those experiments are not in this candidate.
- Restoring after a baseline control initially retained old object timestamps
  and reused the baseline ELF. Identical binary identity exposed that error.
  Fresh source times forced the affected recompile; the final distinct ELF
  and actual client pass are retained. Source hashes alone were not accepted
  as evidence that the restored binary had consumed those sources.

External Fcitx Hangul did not reach a passing checkpoint. Root-style composition
first exposed reset-before-Return. Subsequent root/callback profiles stalled
on the observe action after experimental key-ownership/deferred-paint changes.
The bounded investigation stopped. Local signed WIP `59f4138b1` and its worktree
retain the source; captures, provider logs and the separately instrumented trace
remain canonical. PR409's IME path is unchanged in this ready candidate.
No additional external-IME trial or claim follows from the local Compose pass.

An additional diagnostic mapped and destroyed Form's entire frame under an X
server grab, then required the process to survive. Both adapter variants and
unchanged PR409 exited SIGABRT. That probe exceeds stale-action refusal and
exposes inherited whole-frame lifetime behavior; the exact fatal opcode remains
unestablished. It is retained as the explicitly failing `--whole-frame-destroy`
diagnostic, not weakened into a pass or silently discarded. The adapter's new
coordinate query consumes only its own expected BadWindow by request serial and
frame ID. Other asynchronous errors retain their existing policy. Broader frame
retirement stays open with the owning Form/input acceptance.

## Documentation, review and retention

`make check`, whitespace, Python syntax and Go formatting checks pass.
Asciidoctor 2.0.20 rendered the affected Form manual. Mandoc returns 3 for both
baseline and candidate: both share the mso/LINKSTYLE errors and existing format
warnings. The new section adds one long roff source line and the renderer's
usual paragraph-after-heading warning. Its actual 80-column formatted prose
was inspected and is readable. No clean lint or full #43 manual pass is claimed.

Canonical evidence is under
`builddir/codex-2026-11-29/r1-text-shaping-atspi`; raw paths/digests are in the
receipt. The held WIP and latest source/build inputs remain retained. The one
FreeBSD child is stopped and retained for incremental reuse, with its entire
parent chain preserved. Only the owned duplicate main-source tar was retired
after verifying its Git commit identity; source remains in Git/worktrees.
The Linux build will be retained locally after canonical evidence validation;
no remote image, hosted CI, release or external notification is selected.

Separate peer-agent source/evidence review by `/root/batch_review` found no
material blockers for this bounded component. It checked the production hashes,
final passing client, comparison arithmetic and all 336 retained artifact pins.
The configured signing key verifies against the existing project allowed-signers
file; no trust/security configuration was changed. Focused offline Go vet also
passes after sourcing its PWD-dependent SDK recipe from the project root.
This is a second examination, not independent human assurance. Full native
support/install, external IME, collection semantics and release qualification
remain open. Physical input/display stays with #79 and docking with #222.
#43 and #80 remain parked.
