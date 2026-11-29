# Workspace layout and snapping qualification

The focused #220 batch reused the Ubuntu 24.04 ARM64 build from
[PR387](VERIFICATION-2026-11-23-WORKSPACE-CLOSURE.md). The runtime product
sources are unchanged from that build. The layout policy executable passed.
The three Xorg dummy scenes each passed five cases using the revised fixture.

The [placement contract](../decisions/WORKSPACE-LAYOUT-DOCKING-2026-11-11.md)
and earlier [mixed workspace evidence](VERIFICATION-2026-11-11-WORKSPACE-MIXED.md)
provide the precedence, bounded geometry, struts, topology and ownership
baseline. The new scenes exercised actual keyboard dispatch for columns,
with a size-hinted client that kept its size increments. Explicit master-stack
and floating actions verified the split and restoration. The scenes preserved
transient, sticky and fullscreen geometry and a newer user move. Floating
restored the surviving windows after destruction and discarded ownership
after a committed simulated unplug.

The configured snap policy applied screen-edge attraction and a vertical
grid on desk 0. The same pointer request on desk 1 preserved the requested
position. Both moves kept client dimensions. The first pointer fixtures
failed before movement. The final fixture selected the style before invoking
the ordinary Move command by key, then moved the pointer and accepted with
Enter. A dummy-server millimeter change did not commit a new scale in this
slice. The final ownership case used a committed unplug and reused the prior
mixed-scale evidence.

| Configuration | Keyboard columns | Pointer move range | Core CPU | Core peak RSS growth |
| --- | ---: | ---: | ---: | ---: |
| Slate dark | 54 ms | 106–112 ms | 30 ms | 0 KiB |
| Dune light | 53 ms | 108–108 ms | 30 ms | 0 KiB |
| Classic enlarged | 52 ms | 53–108 ms | 30 ms | 0 KiB |

Times are rounded. Input observations include fixture polling and final
geometry checks. The resource samples cover the core over each scene.

Each finished master-stack capture shows the left client and two stacked
clients below the panel, with visible title bars and controls. Enlarged
Classic uses DejaVu Sans Mono at 18 points. The scenes cover virtual output
geometry. Physical docking remains under #222.

The [installed ARM64 profiles](VERIFICATION-2026-11-11-DOCKING-NATIVE.md),
[FreeBSD AMD64](VERIFICATION-2026-11-13-DOCKING-AMD64.md),
[Ubuntu AMD64](VERIFICATION-2026-11-13-DOCKING-AMD64-TAIL.md) and
[OpenBSD AMD64](VERIFICATION-2026-11-13-DOCKING-OPENBSD-AMD64.md)
qualify the unchanged product's build, install and profile behavior in
their recorded scope. The layout and snapping interactions here ran on Linux.

| Configuration | Evidence SHA-256 | Capture SHA-256 |
| --- | --- | --- |
| Slate dark | `d74686c1cc064f864b3950d4804ac7aba0fccc656bbc3e685a5ccfaa37765d33` | `6cb0aa12766cae1f8ea904c4e05f2d65078a9cbfdbfd79b7ff8348a63edb64ea` |
| Dune light | `448c520b96d98cff9f8d280a9b8d7bf5bb262f436d41c7ff76373f97a70adec7` | `7cfc5ecddc545b3e416cb3314c29335f5508953826e09a34c0c57c90d9986506` |
| Classic enlarged | `db907a9e9bd4826b0b0651a42d22c6503c4c5ea910a4fee1b2a81c51f6f38d19` | `37d81ba220ee7080ef00d53c3a26adc0d20b90e4b230394218270175c715fc21` |
