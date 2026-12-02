# R1 clipping request counts

This [#210](https://github.com/gonz0w/fvwm-x/issues/210) fixture-only
checkpoint reuses the [PR429 clip profile](VERIFICATION-2026-12-01-DRAWING-CORE-FALLBACK.md)
at merged commit `acbf82c62032bed891a8ca407fe9b4d2e0d4a458`. The test
draws the same warmed text, font, coordinates and rectangle on a private
Xvfb display for each measured operation. Its control replays the pre-G1
Form clip sequence from `aa4792c665622bb222b3939f7354f485b54bf05e`
using XSetRegion, the real text renderer and clip reset. Both clipped
cases omit Form's background clear, which the caller issues separately.
The control uses the current build's Xlib and text renderer.

Each measured operation starts after XSync. XFlushGC accounts for deferred
GC changes before the probe reads the NextRequest delta. The count covers
requests allocated by Xlib during the operation. Timing and wire round
trips require separate measurements.

| Backend and Xvfb profile | Unclipped | Pre-G1 Form sequence | Shared helper |
| --- | ---: | ---: | ---: |
| Xft, Render enabled | 5 | 7 | 7 |
| XFontSet, Render enabled | 2 | 3 | 3 |
| XFontSet, Render disabled | 2 | 3 | 3 |
| XFontStruct, Render disabled | 2 | 3 | 3 |

The helper matches the pre-G1 Form request count in all four observations.
The three existing Meson tests passed, including clipping, cleanup,
unclipped reuse, zero no-op and allocation-failure requests and zero X
errors. The incremental Linux ARM64 GCC build compiled and linked only
the probe. The already provisioned offline lab was stopped after export.
The local `drawing-request-counts` directory beside the isolated checkout
holds the three measured receipts. The probe SHA-256 was
`26bdee9de8daf57be74c674746c93c8f1c5c11102afa7cddc2013be18e8d2682`
and the Meson test log SHA-256 was
`6663946e88fb2d1f0fdfec40ceea69dd286d464929608e80ac9bcbadffa4f5fc`.

Reuse the [matched application samples](VERIFICATION-2026-11-03-DRAWING-GLYPHS.md)
for their recorded idle, CPU, memory and latency observations. Whole
consumer request counts, wire round trips, pending-resource coverage and
remaining support profiles still need their own results.
