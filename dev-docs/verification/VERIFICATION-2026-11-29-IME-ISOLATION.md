# IME baseline isolation: diagnostics ready, correction held

Owners: TEXT-01 #54 and A11Y-01 #57. Base: merged PR410 `0e0e23608`.
The ready checkpoint adds non-installed diagnostics and this evidence. It changes
no production text, input, accessibility, dependency or configuration behavior.
The attempted correction is retained, signed and unmerged at
[`2c9802621`](https://github.com/gonz0w/fvwm-x/commit/2c9802621fbbbedc34fd2841d6bc22070a9545df),
branch `codex/r1-ime-isolation`. **Do not merge that branch as qualified IME work.**
Both owner issues remain open; #43/#80 stay parked and physical #79/#222 flagged.

## What was isolated

The independent root-style Xlib client commits exact Hangul `가` (`eab080`)
through Fcitx5 Hangul using actual XTest press/release events. Its ASCII and
Backspace controls also pass. It filters before lookup and offers nondestructive
stdin snapshots. A snapshot alone is not a protocol-completion barrier: the
fixture waits for the actual lookup/commit record first.

The unchanged PR409 Form was rebuilt from `ac0ce66de`, with fresh source times.
Its ELF is `896fa0e8c120a5c3a2d6ef933ccdf00df38ad02158f9ff8fd9fc407c595cb586`.
It stalls before startup acknowledgement: one reset returns, the next reset
enters without returning; no event was filtered. Source maps startup resets to
`Restart` and the default `DoCommand`, but no stack proves the second call site.

Retained merged-main ELF
`7bfa0aa703deaefb78c5b1dbeaf4befa2541d8ceb52838c0741be00be0bc826c`
starts under the same fixture. Trace records 81–88 filter the `r`/`k` presses
and releases. Records 89–94 reset before filtering Return, then lookup returns
only `0d`; no Korean commit arrives. This reproduces the lost composition with
real events, separately from the previous synthetic-event fixture. The failure
is not established as an AT-SPI regression: the pre-adapter baseline also fails,
although at an earlier stage in its single run.

The diagnostic shim never rewrites events, arguments or results, calls additional
X functions or frees reset strings. It records filter/lookup/reset/focus calls
in a new regular file, bounded to 4096 records/1 MiB, with truncation reporting.
File writes can perturb timing. `O_NONBLOCK` does not bound regular-file latency.
The shim is diagnostic only and is never installed or linked into Form.

## Attempt and stopping result

| Run | Observed result |
| --- | --- |
| Initial reference fixture | ASCII succeeded; Backspace snapshot raced its forwarded event; teardown closed Xvfb too early and lost JSON. Raw logs retained. |
| Corrected independent reference | Exact ASCII, Backspace and Hangul commits passed. |
| Rebuilt PR409 | Startup reset stalled; Form eventually needed SIGKILL. |
| Unchanged merged main | ASCII passed; Hangul lookup deadline failed after reset-before-Return. |
| First correction | Build and policy passed; startup stalled before its first focus trace. |
| One startup-stage diagnostic | Instrumented correction completed ASCII and Hangul; does not explain the earlier startup wait. |
| Final clean correction, no shim/prints | Seven exact-value observations passed; hide/remap stalled and required SIGKILL. Overall **failed**. |

The final held ELF is
`47c7f72081261796893fb488eb354d2a2a5a524e1cb349f8e08a9b42f79bee48`.
Its successful observations are ASCII; Hangul Return; immediate Hangul after Tab;
immediate Hangul after a real pointer field change; preedit Backspace to `ㄱ`;
restart and focus-loss workflows returning only `z` after provider toggling.
Those workflows reactivate/deactivate the provider before observing values, and
F12 itself resets composition. They do not isolate which step cancelled the
pending text. Cancellation by restart/focus loss alone remains unproved. The fixture
uses 150 ms between keys and 250 ms before its F12 value observation, recorded
as timing assumptions. These are exact field-byte observations, not proof of
inline preedit painting or arbitrary burst-input correctness.

The hide request unmapped the frame, but remapping did not finish. All processes
were alive at the deadline; Form's wait channel was `do_sys_poll`. Kernel stacks
were denied and no debugger was installed. The final run had no shim, so its
exact blocking call remains unproved. Long/scrolled input, provider loss and
clean external teardown were **not reached**. Do not report them as passes.

The held correction filters external/unknown methods before reset, skips empty
startup/duplicate resets, and preserves early cancel-and-act only for an explicit
first libX11 `@im=none`/`@im=local` modifier. A separate review caught a field-owner
lag; the final candidate rebinds at each actual transition before a new commit
can arrive. It also guards context retirement during filtering and avoids a
redundant reset during close. `XDestroyIC` can itself wait: this is not a
nonblocking teardown solution. The attempt limit is reached; production stays
held. The next finite investigation must establish cancellation/withdrawal
protocol progress with the retained source and failure, not rerun for green.

## Fresh checks and valid reuse

On the final held candidate, the input policy unit executable, nine local Compose
cases, sixteen editing/paint cases and eight actual libatspi checks passed.
Assistive focus uses the same repaired `form_focus_input` helper as native field
traversal; external IME immediately after an AT-SPI focus request was not directly
executed. These partial passes do not waive the failed external checkpoint.

Both diagnostic C files compiled with GCC, C11, `-Wall -Wextra -Werror` against
the retained generated config and Xlib headers. Driver syntax, repository and
whitespace checks passed. The held manual rendered; that behavior documentation
is excluded from the ready checkpoint with its production changes.

Reuse [PR410 evidence](VERIFICATION-2026-11-29-R1-TEXT-ASSISTIVE.md): the ready
checkpoint leaves all production helpers, adapter objects, fixtures used by the
comparison, fonts and dependencies unchanged. Its Unicode/shaping samples,
readonly checks, three theme scenes, service-absence observations and early BSD
results retain their exact original scope. No full matrix was repeated. Those
results never qualified the held IME path or the complete #54/#57 contracts.

The lab is Ubuntu 24.04 ARM64 userspace, GCC 13, Linuxkit `6.12.76`, running in the
retained Docker Desktop Linux VM on the local Mac. It uses libX11
`2:1.8.7-1ubuntu0.1`, Xvfb `2:21.1.12-1ubuntu1.9`, Fcitx5 `5.1.7-1build3`, Hangul
`5.1.1-1` and libhangul `0.1.0+git20230314-2build1`. No new downloads were needed.
This is Linux ELF/X11 execution, not physical hardware, native Linux sanitizer
qualification or another support profile.

## Reproduction and retention

From a configured source root, using an owned output directory:

```sh
cc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror \
  -I. -I"$build_dir" tests/live_x/xim_reference.c \
  -o "$probe_dir/xim_reference" $(pkg-config --cflags --libs x11)
cc -std=c11 -D_POSIX_C_SOURCE=200809L -D_GNU_SOURCE \
  -Wall -Wextra -Werror -fPIC -shared -I. -I"$build_dir" \
  tests/live_x/xim_trace.c -o "$probe_dir/xim_trace.so" \
  $(pkg-config --cflags x11) -ldl
PYTHONPATH=tests/live_x python3 tests/live_x/form_ime_isolation_live.py \
  --reference "$probe_dir/xim_reference" --shim "$probe_dir/xim_trace.so" \
  --artifacts-dir "$new_reference_evidence"
PYTHONPATH=tests/live_x python3 tests/live_x/form_ime_isolation_live.py \
  --module "$form_binary" --shim "$probe_dir/xim_trace.so" \
  --artifacts-dir "$new_form_evidence"
PYTHONPATH=tests/live_x python3 tests/live_x/form_ime_isolation_live.py \
  --module "$form_binary" --acceptance --artifacts-dir "$new_acceptance_evidence"
```

The driver requires Xvfb, XTest, a session dbus-daemon and Fcitx5 with its Hangul,
XCB/XIM, D-Bus and classic UI addons. These are fixture prerequisites, not new
product dependencies. Every run requires a fresh evidence directory; the shim
refuses existing trace files. Each run owns its display, bus and provider.
The final driver extends the earlier diagnostic version with uninstrumented
scenes; hashes in the [machine record](VERIFICATION-2026-11-29-IME-ISOLATION.json)
identify each version actually executed.

Raw evidence, source archives, baseline/failed/instrumented/final binaries and
probe objects remain under the owning ignored
`builddir/codex-2026-11-29/r1-ime-isolation`. All 103 guest evidence files were
verified byte-for-byte against the host capture, totaling 551,544 bytes; the
complete initial retention set including executables was about 10.8 MB. The
baseline image and stopped owned container remain reusable; no prior worktree,
VM child/backing chain or other owner's resource was changed or removed.

Primary source analysis supports the reset/forwarding risk, rather than proving
the final hang's stack: libX11's
[reset implementation](https://github.com/openbsd/xenocara/blob/master/lib/libX11/modules/im/ximcp/imDefLkup.c),
[forwarded-event filtering](https://github.com/openbsd/xenocara/blob/master/lib/libX11/modules/im/ximcp/imDefFlt.c),
[local selection](https://github.com/openbsd/xenocara/blob/master/lib/libX11/modules/im/ximcp/imLcIm.c)
and [dispatch](https://github.com/openbsd/xenocara/blob/master/lib/libX11/modules/im/ximcp/imInt.c).
These upstream sources are not proof of the exact installed Ubuntu source bytes.
