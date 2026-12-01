# Retained shaping-run candidate boundary

Owner TEXT-01 #54; base merged PR423 `927589ad2`. This batch extends the existing
PangoXft evaluation. It does not select a production dependency or rendering
replacement. Unicode/grapheme and shaping choices remain separate.

## Question and success criteria

Can one retained layout supply drawing, cursor/hit positions, wrapping/ellipsis
and bounded literal-byte edits without rebuilding an independent text engine?
The previous Pango comparison collected aggregates and one midpoint hit, then
released each layout. Those observations did not establish this consumer path.

The candidate must retain one PangoLayout through its measurement, paint and
interaction operations; preserve exact UTF-8 bytes; reject malformed/NUL and
over-limit operations atomically; and distinguish byte indices, code points,
cursor boundaries, glyphs and actual pixels. A hit's trailing-character count
must be translated with checked UTF-8 iteration, not added to a byte index.
Visual movement retains Pango's index/trailing affinity and sentinel handling.
Mixed bidi text must not be reduced to monotonic logical-prefix widths.

The frozen18-case corpus supplies independent expected cursor-byte boundaries.
Eight named edits supply independent literal-byte results. These finite oracles
do not establish that Pango cursor attributes implement all Unicode17 extended
grapheme rules. Missing glyph counts/font files are observations; rendering a
missing-glyph box does not pass font coverage. Candidate atlas colors/sizes are
representative evaluation scenes, not a fresh shipped desktop-theme pass.

## Why no Flocale-prefix facade

Production Flocale retains legacy encoding, combining/bidi preprocessing,
fontset/core/Xft and font fallback ownership. FlocaleTextWidth re-encodes and
reorders the supplied string. Form currently hit-tests independently measured
logical substrings. A wrapper around those prefix measurements would not prove
that they share the glyph/context/bidi geometry used to draw a whole string.
This is an architectural limitation of that proposed wrapper, not a newly
reproduced production defect. Do not change the accepted legacy path by inference.

Direct HarfBuzz still needs caller-owned script/bidi itemization, fallback,
wrapping and hit policy. PangoXft is the narrower next experiment because its
existing layout already provides those services over Xft without adding a Cairo
candidate to this batch. No GTK widget or toolkit is used or installed here;
Pango's GLib/GObject/font/runtime/build costs still count as dependencies.

## Scope of results and adoption

The source-bound verification report owns observed results and failure receipts.
Even a passing candidate leaves production shaping adoption **deferred** until
its supported-platform, complete dependency/install/upgrade cost and real
consumer contracts are qualified. Reuse the recorded scalar/x/text/utf8proc/
libgrapheme/HarfBuzz/Pango comparisons; their differing operations are not an
equivalent-widget performance ranking. This candidate's additional edit/paint
work cannot be compared directly to their earlier aggregate timings.

A later optional pilot must name a shipped consumer and its legacy/disabled
fallback, font/scale-generation lifetime, text/icon composition, event budget,
input/assistive index mapping and rollback. An initial Form UTF-8 label viewport
is a possible limited consumer; that is a proposal, not selected implementation.
Editable Input migration additionally needs visual bidi caret/selection policy
and real XIM/IME acceptance. No candidate pass replaces those checks.

The full issue remains open for shared measured production runs, matching and
normalization/version decisions, remaining control/font-loss/mixed-scale/icon
input coverage, comparable repeated costs and Linux/FreeBSD/OpenBSD AMD64/ARM64
qualification. Hardware #79/#222 stays flagged; #43/#80 stays parked.

## API references

The checked Pango contract distinguishes [layout geometry](https://docs.gtk.org/Pango/class.Layout.html),
[hit index and trailing characters](https://docs.gtk.org/Pango/method.Layout.xy_to_index.html)
and [visual movement and sentinel positions](https://docs.gtk.org/Pango/method.Layout.move_cursor_visually.html).
These are API references, not substitutes for FVWM-X runtime evidence.

## Observed disposition

The [Linux candidate checkpoint](../verification/VERIFICATION-2026-12-01-SHAPED-RUN-CANDIDATE.md)
passes the finite geometry/edit/paint contract after the recorded contextual-
caret and capture repairs. Retain PangoXft as a viable candidate for a later
optional label pilot; production adoption remains deferred. Font coverage gaps,
five unexecuted target profiles and complete cost/consumer acceptance prevent
that pass from selecting a shipped shared text engine. No additional candidate
or production migration joins this completed batch automatically.

The later [platform/cost checkpoint](../verification/VERIFICATION-2026-12-01-SHAPING-PLATFORM-COST.md)
adds FreeBSD ARM64 ordinary/enlarged qualification and repeated same-candidate
Linux/FreeBSD ARM64 observations with specified package/ELF costs. Four target
profiles, full consumer/font/input and complete adoption costs remain open;
production adoption is still deferred. Package-root differences are not new
OS installation or resident-memory estimates.
