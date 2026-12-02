# R1 drawing during a pending Colorset update

This [#210](https://github.com/gonz0w/fvwm-x/issues/210) fixture checkpoint
uses merged PR430 `e4a37a926fbef64fda4a04b8b601a63af9fcb3af` as its base.
An isolated 24-bit Xvfb session runs real FvwmForm and FvwmButtons clients.
The test worker signals after receiving the replacement input and holds its
blue result until the fixture releases it. The core Colorset snapshot
continues to expose the old pixmap while the worker is held. The fixture
issues Expose through XClearArea and checks the actual window pixels.

| Consumer | Initial red background and white text samples | Held red after Expose | Blue background and white text after release |
| --- | ---: | ---: | ---: |
| Form | 393 / 39 | 393 / 39 | 393 / 39 on the same window |
| Buttons | 963 / 45 | 963 / 45 | 963 / 45 after reopening |

The observer confirmed destruction of the Buttons window before worker
release and saw the original Colorset pixmap still published at that
point. It recorded one expected retired-window observation and zero
unexpected X errors. Form stayed on the same window across publication.
The newly launched Buttons window used the updated Colorset.

The default core `image-colorsets-xvfb` case passed on the first run.
The new `drawing-pending-colorset-xvfb` case reached Form repaint but
failed a fixture assertion that required the reopened Buttons window to
have a different numeric XID. X reused the ID after the observer had
confirmed destruction. The corrected fixture records reuse and keeps
the destruction and blue paint checks. Only the new case ran again,
and it passed with the same C binaries.

The focused Linux ARM64 GCC profile reused the prior offline container,
then stopped it after exporting both outcomes. The local
`drawing-pending-colorset` directory beside the isolated checkout holds
the initial failure, passing core receipt, passing retry and binary
hashes. The final consumer evidence SHA-256 is
`4ddc8262aa95aa7424af59308c89a4582bdc3e332d986e44361b6d41202d1619`.

Reuse the [request-count checkpoint](VERIFICATION-2026-12-01-DRAWING-REQUEST-COUNTS.md)
and [mixed-scale observations](VERIFICATION-2026-10-27-VIEWPORT-SCALE.md)
at their recorded scopes. Whole-consumer wire costs, other supported
profiles and remaining resource and lifecycle cases stay open.
