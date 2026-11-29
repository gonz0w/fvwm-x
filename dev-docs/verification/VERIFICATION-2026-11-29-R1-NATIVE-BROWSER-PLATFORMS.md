# R1 native Form and browser support checkpoint

This checkpoint exercises the Form and file browser product at
`6c9e8665aeecc9ae9c5620170ca3b191366b2f05` (PR406). The test
fixture respects the filesystem's pathname limit and still requires
multipart F1 reconstruction. The runtime binaries use the product source above.

## Actual X checks on the remaining profiles

One Slate Dark scene per profile starts Xvfb and launches the matched
native FVWM core, Form, MFL, desktop and browser. At 1× it checks keyboard
traversal, complete F1 values and paging, parent draft and selection
continuity, stale callbacks, and orderly teardown. The BSD and Linux
AMD64 profiles also run the compiled module-scale receiver policy. Physical
monitor and input coverage remains with the release hardware checks.

| Support profile | Recovered path | Scene receipt SHA-256 |
| --- | ---: | --- |
| Ubuntu 24.04 AMD64 | 1114 bytes / 3 parts | `1be675bd9cec598ad9e1f568484f38aff170218540eb1196247d5c94ae4eca3d` |
| FreeBSD 15.1 ARM64 | 808 bytes / 3 parts | `77bcecd136d1fb6afca5e1c930dc0b86c34fcfbc6f926d9d64987944b55c355e` |
| FreeBSD 15.1 AMD64 | 808 bytes / 3 parts | `686ea8a4c0575aee91f7caf94d9bc351a24d95680641dccf5acaf48bbafa5893` |
| OpenBSD 8.0 ARM64 | 808 bytes / 3 parts | `77947d09061da2bdae68e447e9e35bf4e00d4d97b2c8945ba3ab33f1c6745bf6` |
| OpenBSD 8.0 AMD64 | 808 bytes / 3 parts | `9ebbe48c457ae72a2e19ced1e1e19f532384dddaf8e01515273fb21282b6076d` |

The AMD64 jobs use CPU emulation. The BSD runs use pinned local images
and the pinned Go SDK. OpenBSD AMD64 reuses a verified PNG prefix and
checks its ABI against the current guest. The FreeBSD AMD64 cold run
expired during PNG preparation. Its recovery uses an existing prepared
FreeBSD 15.1 disk as a read-only backing file with a private overlay.
It imports the current source and verifies the retained SDK and PNG
identities before building the selected targets.

The first OpenBSD AMD64 run rebuilt the product and passed the receiver
policy. The browser fixture issued its first state query during native
Form startup and received a deadline error. The fixture now uses the
existing lightweight native relay and waits for a matching browser render
receipt within the original readiness deadline. The Linux AMD64 control
passes with the same product binaries. The OpenBSD retry uses verified
binaries from the first build. A retry guest with the donor attached
stalled at boot and was stopped. An ARM64 OpenBSD guest exported only the
selected binaries from the donor's read-only filesystem. The first replay
verified the binary hashes and then stopped at a stale unmount command
before launching X. The corrected replay uses the same binary archive and
fixture without the obsolete mount operation.

Evidence and source identities live in
`builddir/codex-2026-11-29/r1-native-browser-platform`.

## Reused acceptance

The [previous qualification checkpoint](VERIFICATION-2026-11-29-R1-SCALE-PLATFORM-ACCESSIBILITY.md)
links the generation/collection, keyboard, clipping, producer lifetime and
installed browser evidence. It also records passing 19 browser policy cases
on each of the six support profiles, actual Linux ARM64 mixed-output and
readability tests, and the 100%/200% text check. The
[four-scale regression](VERIFICATION-2026-11-29-R1-BROWSER-SCALE-LAYOUT.md)
and previous theme inspections carry forward. This batch adds the missing
native Form/browser results and leaves installed/default-server release
qualification with its existing owner.

The five current native runs complete the browser support row for #69 when
combined with the previously qualified Linux ARM64 and installed scenes.
The [broader installed module inventory](../decisions/MODULE-UI-SCALE-HANDOFF-2026-10-27.md)
remains with #51, including the affected support runs for other MonitorUI
consumers.

Physical mixed-DPI output movement, connector hotplug, display readability
and input remain flagged with #51 and #79. Physical docking remains
with #222. The AT-SPI bridge and real assistive-client checks remain
with #57. #43 and #80 stay parked.
