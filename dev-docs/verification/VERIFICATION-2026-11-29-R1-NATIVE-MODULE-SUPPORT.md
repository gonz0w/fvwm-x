# R1 native module scale support checkpoint

[#51](https://github.com/gonz0w/fvwm-x/issues/51) verifies the shipped
native module scale contract on product source `600a41cb7` (PR407).

## Current checks by target

The selected build covers the core, existing Monitor consumers and
MonitorUI adopters. Enable the optional D-Bus build so Notify and the
Tray SNI implementation compile. The focused policy cases cover snapshot
publication/receipt, actual-pixel legacy Monitor geometry, Pager, and the
Pinboard, Tray and Notify policies. The standalone XEmbed scene exercises
the current Tray, core and MFL on a real X server.

| Support profile | Passed focused policies | Tray scene groups | Tray scene SHA-256 |
| --- | ---: | ---: | --- |
| FreeBSD 15.1 ARM64 | 9 | 18 | `ca2088cdaccd56b645a611a07d62935d320906045210dfb85fcac52ff46240fa` |
| FreeBSD 15.1 AMD64 | 9 | 18 | `71d56657de76517456f5bd4c1dc5e43c00d1fb4ae1c0e2425c45af397bf3c8f1` |
| OpenBSD 8.0 ARM64 | 9 | 18 | `4a5c7c7ba2d4ff95c67de4f27e7d27259dc23ff1ef13a4273c20bdce4f8cdf72` |
| OpenBSD 8.0 AMD64 | 9 | 18 | `3ba2400bbed36178b2b1489b5f50e542e1d32e4df6e0b50a13287b5679fb7670` |
| Linux ARM64 | 14 | 19 | `86f37a13772462443b810032634973a13b200aef8d961d3fad7b272b9b9c60c6` |
| Linux AMD64 (Ubuntu + Debian kernel guest) | 13 | 19 | `d6bc15f860ad28771cfc17cb28c2a270ac479046b2ce99d3f63c7c51d207b1e4` |

The AMD64 guest jobs run under emulation. These are affected build and
runtime checks. The existing install and authenticated default-X results
carry forward at the source and feature scope documented in each report.
The BSD Tray runs record Linux-only abrupt-exit observation as unavailable.
Linux checked that path with pidfd and verified process identity.

One additional Linux ARM64 real-RandR scene used the same Tray binary
and passed all 20 groups. Applying a work-area reservation moved the host
into the available area. Switching the primary output from 1× to 2×
increased the tray font height while keeping the same host, focus, and
24×20 embedded client pixels. Scene SHA-256 is
`3577ef878dccd298a285725e8fc0c98e548961619f889bd9146736d6efb68d47`.

Linux AMD64's Ubuntu userspace-emulated run passed twelve policies.
Its notification startup assertion and pre-case Tray executable identity
check failed. The Debian AMD64 kernel guest rebuilt the affected consumers
with D-Bus enabled, passed that startup policy and all 19 native Tray
groups, and shut down cleanly. The AMD64 row combines those selected runs.

The current Linux protocol-metadata check compares native C packet
constants and field layout with the generated Perl module library.
The existing native packet types still carry MonitorUI as text in
`M_CONFIG_INFO`.

## Composed acceptance

- The [shipped consumer manifest](../decisions/MODULE-UI-SCALE-HANDOFF-2026-10-27.md)
  lists the MonitorUI inputs, ownership and actual-pixel boundary for each
  consumer. Legacy consumers retain Monitor14, ConfigWin, configured UI
  geometry or event handling as applicable. The installed Perl metadata
  uses the existing packet types and payload conventions.
- [Core/native handoff](VERIFICATION-2026-10-27-MODULE-UI-SCALE.md) and
  [current mixed-output coverage](VERIFICATION-2026-11-29-R1-SCALE-PLATFORM-ACCESSIBILITY.md)
  cover mixed factors, client movement/removal, atomic publication and the
  startup-only policy for late configuration reads. Use the manual for
  fallback precedence and meaning of actual-pixel fields.
- [Form and browser](VERIFICATION-2026-11-29-R1-NATIVE-BROWSER-PLATFORMS.md)
  covers the missing five live Form profiles plus accepted Linux ARM64.
  [PR405's scale results](VERIFICATION-2026-11-29-R1-BROWSER-SCALE-LAYOUT.md)
  cover all four browser factors and continuity on real RandR paths.
- [Pinboard](VERIFICATION-2026-10-28-PINBOARD-ACCEPTANCE.md) and
  [Notify](VERIFICATION-2026-10-30-NOTIFICATION-ACCEPTANCE.md) retain their
  prior six-profile build, nested and installed feature qualifications.
- [Tray protocols and install checks](VERIFICATION-2026-10-30-TRAY-COMPLETION.md)
  and [Tray mixed outputs](VERIFICATION-2026-10-30-TRAY-BAR.md) establish
  the existing XEmbed/SNI and monitor-scale behavior. This checkpoint
  checks the current compiled Tray and preserves the prior install scope.
- [Pager](VERIFICATION-2026-10-08-PAGER-MONITOR.md) and
  [Rearrange](VERIFICATION-2026-10-08-MODULE-MONITOR.md) retain their
  original legacy-record and actual-pixel placement evidence.

These results complete the release contract for #51. Use physical mixed-DPI displays to check readability, connector identity,
hotplug and input under [#79](https://github.com/gonz0w/fvwm-x/issues/79).
Physical docking remains under [#222](https://github.com/gonz0w/fvwm-x/issues/222).
#43 and #80 remain parked.
