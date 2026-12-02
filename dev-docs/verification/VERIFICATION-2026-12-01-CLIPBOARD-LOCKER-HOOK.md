# Clipboard locker startup hook on Ubuntu ARM64

The bounded [#62](https://github.com/gonz0w/fvwm-x/issues/62) /
[#225](https://github.com/gonz0w/fvwm-x/issues/225) experiment used the
unchanged PR427 tree at `65c215108e7dd2f711be6af09b90a7ff0b59b9c5`.
[PR427](https://github.com/gonz0w/fvwm-x/pull/427) already exercises session
pause acknowledgment, refusal before locker launch and terminal logout
with the configured-session fixture. This experiment exercised the real
candidate locker by itself.

Ubuntu 24.04 ARM64 ran XSecureLock `1.9.0-1build1` with libXss
`1:1.2.3-1build3` on a private 800×600 Xvfb display with TCP disabled.
Package simulation and installation showed two additions, zero upgrades and
zero removals, with 83,430 bytes fetched. The first container launch
duplicated the image's sleep entry point and exited. An explicit
`/bin/sleep infinity` entry point corrected the setup. The retry used
two CPUs, 2 GiB and a 256-PID cap. Both disposable containers and the
retained source container were verified stopped.

| Observation | Result |
| --- | --- |
| Independent X client held keyboard and pointer grabs before XSecureLock started. | The callback marker stayed absent. XSecureLock reported both grab failures and gave up. |
| The same launch ran with neither grab held. | The callback marker appeared within five seconds while the process was live. The independent client received `AlreadyGrabbed` for both grabs. |
| The probe terminated the live candidate with SIGTERM. | The independent client could acquire both grabs again. |

The probe ran under a 25-second outer timeout and exited zero. The
keyboard map compiler emitted nonfatal missing-keysym warnings. The local
batch artifacts are `clipboard-locker-readiness/probe.py` and
`clipboard-locker-readiness/probe.log` alongside the isolated `source`
directory. Their SHA-256 values are
`1bcd7090a6daf96759df2e99325378584d62332a37913eb7070c6410ddd9d1b3` and
`79beb49c808184042b5e7c3f3cad0b3d89d1eb64fc47172df118c13f4e1ce62c`.

The [upstream invocation contract](https://github.com/google/xsecurelock/tree/v1.9.0)
allows a post-lock command. The [v1.9.0 implementation](https://github.com/google/xsecurelock/blob/v1.9.0/main.c#L1489-L1493)
checks background mapping and visibility plus saver mapping for its one-shot
notification. The competing-grab and termination observations support using
that callback as startup evidence. An exit or EOF must keep clipboard paused.
The probe exercised neither PAM authentication nor session/coordinator
integration with the real locker. Continuous readiness, authenticated unlock,
suspend ordering and physical behavior still need their respective acceptance.
Capture stays disabled, and clipboard restore remains gated on an accepted
release contract and session boundary.
