# Finite TEXT-01 comparison prototypes

These standalone programs compare the #54 alternatives without changing the
production build, dependencies or installed programs. The lead owns Linux/BSD
execution, cost inventories, the adoption decision and integration. A successful
prototype is not acceptance of the shipped text engine or a support profile.

From the source root, in an already authorized environment with the candidate
development packages and compiler, build separate executables:

```sh
python3 tests/text_eval/build.py --backend all --out /tmp/text-eval
python3 tests/text_eval/check.py /tmp/text-eval/scalar /tmp/text-eval/utf8proc
/tmp/text-eval/pangoxft --backend pangoxft --iterations 1000 \
    --font 'DejaVu Sans' --size 12 --width 160 \
    --workload tests/text_eval/workload.tsv
```

`all` stops on the first unavailable dependency. Select one backend to isolate
it: `scalar`, `utf8proc`, `libgrapheme`, `xft-scalar`, `harfbuzz`, `pangoxft`,
`pangocairo`, or `xtext`. Xft and PangoXft require an existing authorized X
display through `DISPLAY`; this tool never starts a server. `CC` and `GO` select
existing compilers. No package installation or network download is performed.
Use `PKG_CONFIG_PATH` for the lead's pinned libgrapheme prefix. `xtext` builds
against the existing FvwmPrompt vendor tree, without adding a Go module.
Build commands, including library flags and pkg-config version, are JSON lines.
`utf8proc` separately reports its runtime library and Unicode data versions.

Each invocation prints one JSON object per case followed by a summary. Exit 0
means available boundary/normalization assertions passed; 1 means an assertion
or backend operation failed, 2 means invalid input/options, and 77 means backend
initialization was unavailable. Missing glyphs are reported observations, not
silently replaced successes. `check.py` verifies output, known boundary/edit
positions, metric presence and invalid-option rejection. It does not judge
glyph appearance or mixed-direction visual correctness.

## Frozen input and expected behavior

`workload.tsv` v1 has 18 cases shared by every backend: ASCII, combining marks,
emoji ZWJ/family/flags/modifiers, Arabic, an Indic vowel sign, Hangul jamo,
mixed Hebrew/Latin/digits, three edit states, CRLF, sharp-s case folding,
fullwidth text, a 256-byte combining label and malformed UTF-8. It stores exact
hex bytes, a repeat bound, expected scalar/grapheme counts, validity and every
expected grapheme boundary in bytes. These cases avoid relying on the newer
Indic-conjunct rule; they are a finite reference, not Unicode conformance data.
No bytes are normalized in place. Input is bounded to 32 cases and 8192 bytes
per case. NUL and empty cases are excluded from this label workload.

`edit_backspace_byte` is the start of the final scalar or grapheme, showing the
bytes a final backspace would preserve. The three edit states are independently
measured strings; this harness does not implement a widget or simulate XIM.
Malformed bytes advance individually only in the actual project scalar decoder
and Go decoder; candidate segmentation/layout operations are skipped and
reported as `null`. This deliberately avoids inventing a shared replacement
policy. The original four malformed bytes remain unchanged.

| Backend | Operations actually exercised | Remaining caller work / limits |
| --- | --- | --- |
| scalar | Actual `libs/font_text.h` decoder, scalar carets/final deletion | No grapheme database, normalization, case folding or layout |
| utf8proc | UTF-8 decoding, stateful grapheme breaks, NFC, NFC with case folding | No shaping/layout; exact normalization expectations for combining and sharp-s cases only |
| libgrapheme | UTF-8 character, word and line break iteration | No normalization/case folding or shaping/layout; word/line counts are segments, not linguistic word counts |
| xtext | Go decoder, existing vendored x/text v0.9.0 width lookup/folding | Width folding is not case folding, NFC, grapheme boundaries or pixel width; Unicode version is reported from compiled width tables |
| xft-scalar | FriBidi `log2vis`, per-scalar Xft extents, per-scalar Fontconfig fallback | A scalar model, not the complete current Flocale path: excludes combining preprocessing, private FBidi `shape_n_join`, production font cache, run rendering, wrapping and hit testing |
| harfbuzz | Fontconfig primary font, FreeType, one guessed-script/direction HarfBuzz run | No bidi/script itemization, font fallback, wrap/ellipsis/hit testing or rendering; mixed runs intentionally expose this gap |
| pangoxft / pangocairo | Pango layout through separate Xft/Cairo font maps, cursor attrs, glyphs, unknown glyphs, used font files, word/character wrapping, one-line end ellipsis and midpoint hit query | Layout only, no drawing, screenshots, text/icon composition, editable control, fallback-loss or XIM lifecycle qualification |

Pango's reported graphemes are cursor intervals. Byte boundary vectors are
asserted against this finite input; this does not establish complete equivalence
between cursor positions and every Unicode grapheme rule. Pango hit results
keep its byte index and separate trailing-character count; `null` means the
midpoint was not inside a layout. Width is the unwrapped logical advance.
Xft `glyphs` counts scalar drawing requests, which need not equal shaped glyph
count. `fallbacks` counts scalar fallback selections in the Xft model; it is
zero for the primary-only HB prototype and unavailable for Pango. Font files
list the actual selected paths, separated by semicolons, with visible truncation.
Pango may load different fonts per run; requesting the same family does not
guarantee that family is installed. The default is absolute 12 pixels; callers
can repeat at 24 pixels to model enlarged text, without claiming real scale
generation or monitor qualification.

## Measurement boundary

Repeat each executable in separate processes at least five times with fixed
fonts, workload bytes, size, width, iteration count and environment; alternate
execution order. Preserve the complete JSON lines and report median/range or
dispersion. There is no implicit warmup: the first layout/font loads are part of
`run_wall_s` and `run_cpu_s`. `setup_wall_s` starts at entry to `main` and covers
workload parsing and backend initialization; process loader/startup cost before
`main` requires external timing. Run timers exclude JSON output and teardown.
Pango performs natural layout, wrap, ellipsis and hit work; HB performs one run
shape; Unicode candidates have different supported operations. These times
cannot alone rank equivalent end-to-end widgets. Go also includes allocation of
its output records inside the timed region; C reuses fixed result records.

`peak_rss_bytes` is whole-process `getrusage` peak RSS (Darwin bytes, Linux/BSD
KiB converted to bytes), not allocation count or incremental library memory.
Linux `loaded_objects` records mapped files from `/proc/self/maps` after the
workload; elsewhere it is unavailable. Keep external loader/package tools for
direct/transitive/static/build/runtime/install closure, licenses and complete
versus incremental installed bytes. A mapped library list is not that inventory.
Idle wakeups, process cold startup, allocations and real UI input latency are
unmeasured here; these finite programs exit and have no idle event loop.

Retain commands, input/source hashes, compiler/library/font identities, backend
outputs and distinct failures under the lead's batch `text-eval` output directory
through review/integration. Host smoke artifacts are bounded to 1 MiB. Do not
store binaries, logs, downloaded libraries or generated config in this source
directory. No six-target, native-Linux sanitizer, physical display, toolkit/IME,
assistive-client or theme result follows from compiling these prototypes.

## Production and process qualification tools

With the existing live-X Meson test profile, `tests/text-flocale-x` links the
configured production library. Run the driver against that build:

```sh
PYTHONPATH=tests/live_x python3 tests/live_x/text_flocale_live.py \
    --probe BUILD/tests/text-flocale-x --artifacts-dir NEW_FLOCALE_DIR
PYTHONPATH=tests/live_x python3 tests/live_x/form_text_workload_live.py \
    --module BUILD/modules/FvwmForm/FvwmForm --artifacts-dir NEW_EDIT_DIR
PYTHONPATH=tests/live_x python3 tests/live_x/form_atspi_live.py \
    --module BUILD/modules/FvwmForm/FvwmForm --queued-timeout \
    --artifacts-dir NEW_TIMEOUT_DIR
```

Use `--unicode-scale` separately for actual assistive Unicode offset/caret and
protocol-driven100/200/100 adoption. These require the already provisioned
native Xvfb/XTest and AT-SPI/D-Bus environment. They install nothing. The exact
Flocale probe draws originals and scalar-deleted prefixes; actual Form editing
is characterized separately. Neither establishes grapheme editing or glyph
coverage. ASCII positive ink is required; other missing glyphs remain observations.

Compile `measure.c` against configured config.h with C11/POSIX200809 and the
platform's default feature declarations. `sample.py --binaries DIR --launcher
MEASURE --out NEW_DIR` runs five alternating rounds through this small launcher,
records whole-child costs and controls for inherited parent peak RSS. Set
`PYTHONPATH=tests/live_x`. `costs.py --binaries DIR --form FORM --flocale PROBE
--samples SAMPLE_DIR --out NEW_DIR` collects Linux/Debian installed metadata,
ELF closure, observed fonts and licenses without downloading. Package roots and
private-prefix omissions remain explicit; it does not supply complete toolchain,
idle, allocation or six-target adoption costs. Outputs must remain outside source.

See the [bounded qualification report](../../dev-docs/verification/VERIFICATION-2026-11-29-TEXT-ASSISTIVE-QUALIFICATION.md)
for source identities, retained failures, reuse and outstanding owner contracts.

## Retained shaping-run candidate

`build_shaped_run.py` builds a separate, noninstalled PangoXft candidate using
existing development packages. It does not modify Meson or production linkage:

```sh
python3 tests/text_eval/build_shaped_run.py --out /tmp/shaped-run-build
PYTHONPATH=tests/live_x python3 tests/live_x/shaped_run_live.py \
    --probe /tmp/shaped-run-build/shaped-run-x \
    --execution-profile 'actual OS/architecture and execution mode' \
    --artifacts-dir /tmp/new-shaped-run-evidence
```

The new output directory must be empty. The driver owns one nested Xvfb and
three candidate atlas scenes (dark, light, enlarged classic), with finite
per-probe deadlines. These are evaluation colors/fonts, not a fresh shipped
Desktop theme acceptance run. `--profiles` selects a bounded subset when a
specifically diagnosed correction invalidates only part of the checkpoint.

One retained layout supplies natural measurement, word/character wrapping,
end ellipsis, Xft drawing and cursor/hit geometry. Positions retain Pango's byte
index, trailing-character count and visual affinity; translated literal byte
positions are distinct from code-point/grapheme/glyph counts. Eight programmatic
edits check exact literal bytes. They do not inject native user input or qualify
Form, IME, clipboard or assistive behavior. Missing glyph/font results remain
observations. The frozen corpus is finite cursor-boundary evidence, not a new
Unicode conformance claim.

`--sanitize` builds a separate ASan/UBSan executable in another owned directory.
Run only the affected candidate profile and retain all diagnostics; this does
not substitute for native Linux product sanitizer qualification. The candidate
requires no new package installation or network access from these tools.

The [candidate boundary](../../dev-docs/decisions/SHAPED-RUN-CANDIDATE-2026-12-01.md)
keeps production adoption and complete platform/cost qualification explicit.

## Platform and cost checkpoint tools

`sample_shaped_run.py` repeats this exact candidate workload in five separate
processes. It reuses the small `measure.c` fork/exec launcher; build it against
the candidate's generated standalone config.h:

```sh
cc -std=c11 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE \
    -I/tmp/shaped-run-build tests/text_eval/measure.c \
    -o /tmp/shaped-run-build/measure
PYTHONPATH=tests/live_x python3 tests/text_eval/sample_shaped_run.py \
    --probe /tmp/shaped-run-build/shaped-run-x \
    --launcher /tmp/shaped-run-build/measure \
    --execution-profile 'actual OS/architecture and execution mode' \
    --out /tmp/new-shaped-run-costs
```

The driver owns Xvfb and records the resolved external `true` control, exact
source/workload/font identities, each child's metrics and min/median/max.
The workload includes loader, layout/edit, Xft paint/sync/readback, PPM output
and teardown. It is not a startup-only, idle, allocation or interactive-latency
measurement. Do not compare it directly with the older aggregate backends.
A zero OS ru_maxrss observation does not prove zero resident memory. Record
cache preparation and host-load limits when comparing environments. Use a
private `FONTCONFIG_FILE` and pinned font bytes for controlled-font comparisons;
these tools do not alter system fonts or configuration.

`platform_costs.py --candidate ELF --baseline NATIVE_ELF --out NEWDIR` collects
Debian Linux or FreeBSD installed package/ELF costs without executing either
named binary. Add repeated `--build-root PACKAGE` arguments for the actual
selected development tools/packages. Output directories must not exist.
Unresolved package/ELF observations return1 with partial receipts; tool failure
also preserves its status. Runtime package sets and resolved-file bytes are
separate quantities, not additive or equivalent to RSS/download/install delta.
An unowned executable, private library or base-system file is not free.

FreeBSD uses installed pkg names, dependency edges, byte sizes and license
metadata. Debian reuses the existing collector and conservatively resolves
unique installed virtual providers, using a declared provided version for a
versioned request. Ambiguous, incompatible and unsupported architecture cases
remain partial. Historical collector behavior/results remain unchanged.
Run `python3 -B tests/text_eval/platform_costs_test.py` for the synthetic parser,
closure and provider-policy cases; those tests do not establish native costs.

Build-root closures do not enumerate the complete compiler/SDK/upstream-source
build or establish an incremental build cost without a baseline build profile.
Use the source-bound platform report for executed profiles and outstanding gates.
