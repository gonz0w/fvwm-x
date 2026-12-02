# Form and Buttons X protocol counts

This [#210](https://github.com/gonz0w/fvwm-x/issues/210) observation runs
the [pending Colorset workload](VERIFICATION-2026-12-01-DRAWING-PENDING-COLORSET.md)
through xtrace on the retained offline Linux ARM64 Xvfb profile. The
candidate is merged PR431 `dfa63777f02d54696716939e64e84eb0289e7010`.
The control reverts only the two Form and Buttons caller changes from G1
`0e6fd93ccf55d795392beb1ad722f7c2cbfd6298`. The same core, module
support code, library and fixture remain in use. The two rebuilt control
ELFs differ from the two candidate ELFs. The experiment restored the
original caller sources and verified that rebuilding reproduced both
candidate ELFs byte for byte.

The four runs were candidate, control, control, candidate. The tracer
identifies each module connection through its outgoing WM_NAME, including
the separate original and reopened Buttons connections even when their
window XID is reused. It counts the decoded requests and replies on
those connections from startup through disconnect. Distinct request
sequences with replies are counted separately from reply packets because
ListFontsWithInfo can send more than one reply for a request.

| Consumer connection | Requests | Requests that received replies | Reply packets |
| --- | ---: | ---: | ---: |
| Form | 175 | 68 | 106 |
| Original Buttons | 174 | 63 | 101 |
| Reopened Buttons | 145 | 63 | 101 |

Counts match in all four runs. All runs passed the fixture's pixel and
lifecycle assertions. One control sampled 21 white Buttons pixels
instead of 45 after Expose while the replacement was held. The retained
assertions still observed the old red background and white text. The
other control and both candidates sampled 45 white pixels at that step.
This single sample difference leaves exact repaint convergence
unmeasured. The trace counts do not establish synchronous waits or
round-trip time.

The first setup extracted the retained xtrace package but found Git
absent in the guest. The host continuation silently skipped its patch
from a nested directory, which the identical ELF hashes exposed. It
still produced the first candidate trace and a passing fixture receipt.
The first summarizer also rejected the valid repeated font-list replies.
A strict host patch to the two copies and a summarizer that distinguishes
reply sequences from packets allowed reuse of that candidate trace.
The other three runs used the verified candidate and control binaries.
No system package was installed. The container was verified stopped.

The local `drawing-wire-counts` directory beside the isolated checkout
retains the four traces, fixture receipts, both setup logs, driver and
binary hashes. Its `counts.json` SHA-256 is
`6fc17f0ca9e471045c5a96807093c827924377c05bcaea43230d34f1ad048fb0`.
Reuse the [G1 workload](VERIFICATION-2026-11-03-DRAWING-GLYPHS.md) for
its recorded latency, idle, CPU and memory observations. These X
connection totals cover one workload through a proxy. Blocking waits,
wire timing, broader lifecycle cases and remaining support profiles
retain their own acceptance.
