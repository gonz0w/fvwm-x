# Clipboard C2 metadata and configured-session runtime

The previously authored C2 tests pass on Linux ARM64 in the retained
Ubuntu 24.04 guest under Docker/Linuxkit 6.12.76 on macOS ARM64. Both the
ordinary runs and the race detector passed. Go 1.27.2 used vendored
dependencies with network module resolution disabled. The source is merged
PR426 `4af9507391a26696435e589f664d78dbd8488810`. The tested
`bin/FvwmPrompt` tree is `53bf6d966474cf327c4e5dd6b563a5378bd296de`.

From `bin/FvwmPrompt`, the two invocations were:

```sh
go test -mod=vendor -timeout 45s -count=1 -v \
    ./internal/clipboard ./internal/sessionservice ./cmd/fvwmclipboard
go test -mod=vendor -timeout 45s -count=1 -v \
    ./internal/sessionowner -run 'Clipboard|LockBarrier'
```

The race run added `-race` and used a 75-second test timeout. All four
selected packages passed in both modes. Coverage includes bounded metadata
paging and stale references, cancellation and reply correlation, CLI refusal,
and the configured session lifecycle. The lifecycle fixture observes one
clipboard owner across core restart, blocked startup, a pause acknowledgment
before locker construction, refusal suppressing locker construction, and
terminal logout cleanup. Its numeric peer and locker are fixtures. Actual
locker readiness and unlocking remain #225 work.

This fills the runtime gap in the
[C2 source checkpoint](VERIFICATION-2026-11-02-CLIPBOARD-METADATA.md).
Reuse [C1 native owner results](VERIFICATION-2026-11-02-CLIPBOARD-CAPTURE.md)
and [PR421 metadata view results](VERIFICATION-2026-11-30-NATIVE-CONTROL-CONTINUITY.md)
at their original scopes. Protected text/image transfer and restore,
installation and real locker integration remain open. The installed capture
default remains off.

Logs are retained in the owned `r1-ime-isolation/clipboard-c2-qualification`
directory. Ordinary SHA256 is
`e0600c4377eace8915eb0f83c30450eed73780f2720792ae04bc40a8ae340f07`.
Race SHA256 is
`594b061bb78c28aa1e806e7f03bfa77f407f7d062c72fa263ab1c5b0fce708d0`.
The guest was stopped after the checks. A prerequisite probe found none of
`slock`, `xlock`, or `xsecurelock` on the guest PATH. A real-provider
checkpoint needs an environment with an approved provider available.
