# IME protocol divergence and mapped focus ownership

Owners TEXT-01 #54 / A11Y-01 #57. Base merged PR412 `00be449b4`.
The selected correction passes the full direct external-IME checkpoint. It
releases XIC focus before Form-owned withdrawal and prevents hidden focus-path
notifications from reactivating that context. Both full issue contracts remain
open. Physical #79/#222 stay flagged; #43/#80 remain parked.

## Evidence that selected the correction

Earlier [withdrawal evidence](VERIFICATION-2026-11-29-IME-WITHDRAWAL.md) showed
focused success and full remap failure. This fresh bounded plan first added API
markers and synchronous Xlib transport hooks. Installed libX11 disassembly then
showed internal XIfEvent/XSendEvent calls bound directly, bypassing preload.
Absent preload records cannot establish absent protocol messages.

A verified lab-only xtrace 1.4.0-1 package (86,604 bytes; SHA-256
`b8c3c212a0390c7495d7a9f87ca81097661e2e4193c7aa3ace436ea2c4c61a4b`)
provided a wire proxy. The focused and full proxy runs reached remap; all ten
full value observations succeeded, including long input and provider loss.
The full receipt nevertheless says failed because the first fixture incorrectly
classified its own cleanup SIGTERM to the proxy as product failure. The corrected
fixture distinguishes proxy status from target exit; no historical receipt was
rewritten. Proxy timing changes meant this was insufficient failure diagnosis.

One amended passive RECORD capture then reproduced the direct full remap hang,
without a proxy or preload in Form. Its observer exited 0 and drained through
EndOfData. The decisive records in `passive-full/xrecord.jsonl` are:

| Record | Observation |
| --- | --- |
| 1298–1300 | Form receives UnmapNotify, FocusOut/Nonlinear, FocusIn/Pointer. |
| 1301–1302 | GET_IC_VALUES opcode 56 leaves Form and is delivered to provider; IMID/ICID both 1. |
| Failure boundary | `151114.472226994` monotonic seconds; remap timed out. |
| 1303 | Form connection window is destroyed during forced cleanup. |
| 1304 | Provider finally sends GET_IC_VALUES_REPLY 57, after that destruction. |

The delivered query is at about `151111.418` seconds. The provider wait channel
was epoll. This demonstrates a delayed provider reply; it does not expose its
internal queue. Upstream Fcitx commit
[5a875292](https://github.com/fcitx/fcitx5/commit/5a8752922f34539da621bf65e78e094789eab573)
fixes XCB events left queued before blocking by moving its reader wakeup after
xcb_flush. Upstream tag 5.1.7 has the older arrangement. That is consistent with
the observed reply arriving only after another event, but installed Ubuntu patch
provenance and internal queue state were not verified. No provider package was
replaced and no universal provider-liveness claim is made.

The passing proxy also supplied a positive protocol control: focused had five
56/57 query/reply pairs and full had nine, all with matching IDs. The full hide
sequence unnecessarily reacquired IC focus on NotifyPointer **before MapWindow**,
then performed another unset/set cycle after mapping. Those focus-path events
are not proof of window viewability. All nine replies were inline format 8;
long XIM messages additionally used X properties.

## Production change

Form tracks frame viewability separately from IC focus intent. It starts the IC
unfocused, records frame MapNotify, acquires focus only for a mapped frame and
avoids repeated acquisition. Its three owned withdrawal sites (command quit,
UnMap, timeout) cancel composition and release existing IC focus **before**
issuing the X withdrawal request. Hidden FocusIn notifications cannot reacquire
it; valid pointer focus while mapped remains supported.

This checkpoint also integrates the previously held fixes: external key/protocol
filtering precedes native cancellation, explicit first libX11 `@im=none/local`
preserves local Compose cancel-and-act, empty startup/duplicate resets are skipped,
field owners are rebound immediately and context loss falls back to ordinary
lookup. Lifecycle filtering retains baseline order. No private protocol wakeup,
new production thread, sleep or mandatory toolkit/dependency is introduced.
Xlib's synchronous IM operations can still wait on a broken provider.

Separate source review found the existing timer withdrawal omitted synchronous
assistive-action revocation. The final delta adds the same hide helper used by
quit/UnMap. It compiled; direct queued timeout-client qualification remains
pending under #57. Existing quit-client observations are not timeout coverage.

## Executed acceptance and reuse

The corrected binary
`c17e9b57c5f000035b0912d36dd35123dd692d2b68a2a4b661fb9c22acbabf5b`
passed all ten full direct value observations with **no proxy, preload or recorder**:
ASCII; Hangul Return; first Hangul after Tab and pointer field changes; composition
Backspace; restart, focus-loss and hide/remap workflows; long/scrolled prefix plus
Hangul; provider-loss fallback. Form and fixture services exited 0; no forced kill.
Cadence was 150 ms per key and 250 ms before F12 observation. Provider toggling
and F12 reset remain part of the cancellation workflows; their individual
cancellation mechanisms are not separately isolated. Inline preedit drawing,
arbitrary burst timing and all other IME providers were not qualified.

Fresh input policy, nine local Compose, sixteen editing/paint and eight actual
libatspi checks passed on that same binary. The final binary differs only by the
timeout assistive-hide call in a path absent from those scenarios. The machine
record pins both binaries. Those passes are reused for that inactive-path delta;
there is no claim they exercised queued timeout actions.

The final build recompiled source with fresh timestamps and the affected manual
rendered. Diagnostic C files compiled with C11/-Wall/-Wextra/-Werror. Repository,
whitespace and Python checks accompany separate review. Broader shaping samples,
readonly checks, themes, service absence and early BSD evidence from
[PR410](VERIFICATION-2026-11-29-R1-TEXT-ASSISTIVE.md) retain their original scope:
Unicode engines, paint/layout geometry, dependencies and theme inputs did not
change. No matrix repetition or new sanitizer/physical qualification occurred.
The remaining support-profile, full Unicode/shaping, inventory and assistive
acceptance gates remain open with #54/#57.

## Reproduction and retention

Use the prior isolation report's shim compile recipe. The RECORD helper adds:

```sh
cc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror \
  -I. -I"$build_dir" tests/live_x/xim_record.c -o "$probe_dir/xim_record" \
  $(pkg-config --cflags --libs x11 xtst)
PYTHONPATH=tests/live_x python3 tests/live_x/form_ime_isolation_live.py \
  --module "$form_binary" --acceptance --record-helper "$probe_dir/xim_record" \
  --artifacts-dir "$new_passive_evidence"
```

For proxy diagnostics add `--shim SHIM --xtrace /usr/bin/xtrace`; `--withdraw-only`
selects the narrow scenario. For clean acceptance use only `--acceptance`.
All directories/files must be new. The passive helper observes its private test
server's clients, not the user's desktop. It bounds blocks to 4096 bytes, total
output to 16 MiB, frees each callback once and drains through EndOfData under a
deadline. Truncation or incomplete tail is explicit failure, prohibiting absence
inference. A separate helper owns the recording connections; no Form X state
moves to another thread. Observer effects remain possible.

The lab remains Linux ARM64 Ubuntu 24.04/libX11 1.8.7/Fcitx5 5.1.7 under Docker
Desktop, as previously pinned. xtrace is a lab-only input with existing libc;
RECORD uses already installed Xtst. Raw 78 files totaling 4,505,992 bytes were
verified byte-for-byte on host capture. Inputs, unique failures, accepted/final
executables, package and traces remain under the owned ignored
`builddir/codex-2026-11-29/r1-ime-isolation/protocol`. The owned lab is stopped;
only sleep remained at stop, so its lab exit137 is distinct from product exit0.
No prior source, image, BSD backing chain or other owner's resource was removed.
See the [machine record](VERIFICATION-2026-11-29-IME-PROTOCOL.json) for exact pins.
