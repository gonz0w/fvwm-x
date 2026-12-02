# Form and Buttons X reply waits and timing

This [#210](https://github.com/gonz0w/fvwm-x/issues/210) experiment reused
the byte-verified candidate and pre-G1 caller-control modules and the four
passing traces from [PR432](VERIFICATION-2026-12-01-DRAWING-WIRE-COUNTS.md).
Each measurement mode ran the existing pending Colorset workload in
candidate/control/control/candidate order on private Linux ARM64 Xvfb.
All twelve workloads passed with identical sampled paint and lifecycle
receipts. The retained offline lab was stopped after export.

## Direct Xlib reply calls

A private preload on Form and Buttons only timed calls to interposable
`_XReply`. Inside those calls it also counted nonzero-timeout `poll`
calls that returned readability on the same X connection. One candidate
Form call had two such polls. Every observed reply call succeeded and
included at least one readable poll.

| Connection | Calls per variant, pooled | Candidate median / max (µs) | Control median / max (µs) |
| --- | ---: | ---: | ---: |
| Form | 8 | 24.3 / 71.5 | 32.7 / 55.1 |
| Original Buttons | 6 | 34.0 / 61.8 | 28.8 / 62.9 |
| Reopened Buttons | 6 | 34.9 / 40.8 | 35.8 / 50.2 |

These calls are the subset exposed through this dynamic symbol. For
example, the wire trace observes 68 response-bearing requests on Form
in one workload while the direct probe observes four Xlib reply calls.
A readable poll can complete immediately if data is available. Its
elapsed time and the enclosing call duration do not prove that the
scheduler put the client to sleep. The probe excludes normal idle polling
outside these calls. The sample size and mixed ordering of the medians
and maxima leave a performance change unestablished.

## Proxy request-to-reply intervals

Stock xtrace writes monotonic timestamps in one-millisecond increments.
Its first four workloads passed and matched the preceding trace counts,
but most intervals were printed as zero. The focused continuation kept
those receipts and repeated only the four proxy workloads with a
proxy-only formatter that prints monotonic time to nine decimal places.
The workload and modules did not inherit that preload. The decoder
matched replies by connection and sequence and retained both first- and
last-packet times for multi-packet font replies.

| Connection | First reply median, candidate / control (µs) | Final reply median, candidate / control (µs) | Final reply p95, candidate / control (µs) |
| --- | ---: | ---: | ---: |
| Form | 30.1 / 31.2 | 41.9 / 36.1 | 71.6 / 78.4 |
| Original Buttons | 34.9 / 32.6 | 47.2 / 41.3 | 93.2 / 74.9 |
| Reopened Buttons | 32.3 / 40.7 | 41.5 / 47.5 | 86.7 / 100.7 |

Medians and nearest-rank p95 pool two runs for each variant. All four
higher-resolution traces matched PR432 for request, response-bearing
sequence and reply-packet counts. The intervals include proxy formatting,
scheduling and forwarding effects. They measure elapsed time between
two proxy observations. They do not isolate uninstrumented server time
or the duration a module spent waiting.

Local receipts and private instrument sources are under
`drawing-wait-timing` beside the isolated checkout. The direct and stock
proxy summary SHA-256 is
`93c0878393cb55bf79b598c4b25f4d73550e5bd59873efc1cccb3c9f0a3b0592`.
The higher-resolution proxy summary SHA-256 is
`5f5636a47647b21bd665f43bfc31c99497539f1c2e2b9f1ffe2423613f5df51e`.
Other resource and lifecycle cases and remaining support profiles keep
their existing acceptance.
