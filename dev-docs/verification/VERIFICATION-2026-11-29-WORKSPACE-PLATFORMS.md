# Scratchpad and overview platform qualification

This fixture-only checkpoint uses product source
`6e2baa520214553e1e67ee4220541e5ea0ebdb82`. The desktop and core product
files match the source of the retained build and controller test binaries.
The earlier [workspace interaction](VERIFICATION-2026-11-23-WORKSPACE-CLOSURE.md),
[theme captures](VERIFICATION-2026-11-09-WORKSPACE-UI.md),
[enlarged Classic](VERIFICATION-2026-11-11-WORKSPACE-LAYOUT.md) and
[same-XID and refresh](VERIFICATION-2026-11-24-WORKSPACE-LIFETIME.md)
results carry forward.

The mixed-output scene ran on Ubuntu 24.04 ARM64 in the retained local
Linux build. It passed all nine cases on Xorg dummy. Between the initial
settled overview and the final post-replug view, each observed process
had a limit of one CPU second and 16 MiB growth in peak RSS. These are
regression limits for this workload. The interval includes the fixture's
workspace and dock actions, so the deltas cover process work in the
interval, including work outside overview refresh.

| Process | CPU time | Peak RSS growth |
| --- | ---: | ---: |
| FVWM core | 70 ms | 0 KiB |
| FvwmDesktop | 20 ms | 112 KiB |
| Overview Form | 10 ms | 24 KiB |

The previously accepted [label and thumbnail decision](../decisions/WORKSPACE-TOOLS-2026-11-07.md)
selects labels and native icons and defers thumbnail capture. Collection
virtualization carries forward from the accepted palette and workspace checks.

The physical unplug/replug, connector identity and input/display behavior
checks stay flagged under #222.

All 11 scratchpad and overview controller cases passed on each support
profile. FreeBSD used 15.1 and OpenBSD used 8.0. AMD64 cases ran under
CPU emulation. The first Linux AMD64 dispatch omitted the shipped palette
file and failed in setup. Mounting the palette read-only resolved it.
The BSD jobs returned zero and retained the complete test output.
The platform runs qualify the affected controller policy. The existing
[ARM64 installed](VERIFICATION-2026-11-11-DOCKING-NATIVE.md),
[FreeBSD and Debian AMD64](VERIFICATION-2026-11-13-DOCKING-AMD64.md),
[Ubuntu AMD64](VERIFICATION-2026-11-13-DOCKING-AMD64-TAIL.md) and
[OpenBSD AMD64](VERIFICATION-2026-11-13-DOCKING-OPENBSD-AMD64.md)
runs supply build, staging and native X evidence for the unchanged
product. Those live scenes exercise docking. Scratchpad and overview
interaction evidence comes from the focused Linux workspace scenes.

| Profile or scene | Cases | Receipt SHA-256 |
| --- | ---: | --- |
| FreeBSD ARM64 | 11 | `87783ff3d22e823e2426574ccbdf160607e742199cfc6150c8396e766e5b3cf4` |
| FreeBSD AMD64 | 11 | `eb028e0319324f837f4f6ed6a0fff928a8b1680941f56afa56226955bfda163a` |
| OpenBSD ARM64 | 11 | `ff0054ea397cab1e2af951fb85b01c26a2938a0f03027024f99f537f8ba97794` |
| OpenBSD AMD64 | 11 | `b0f1c3577ed15a503706ef77071eaa52b80564fcd763071c0bf5379801a55ed8` |
| Ubuntu ARM64 | 11 | `a0929d58e00ab877d9f937da50f14e08288fcc0f6973dd13e48826dcbea60934` |
| Ubuntu AMD64 | 11 | `077516fcaae5db56d3e8bdf5ee66ae71414eddcb1d8caaa6caec24bde3591937` |
| Mixed-output resource scene | 9 | `b808ebedeaa7c170e267df5c81ea23c4e30f60b0fde516f4c6d274533a51b8ae` |

#221 combines the [workspace policy and core checks](VERIFICATION-2026-11-08-WORKSPACE-TOOLS.md),
the xterm and application interactions, restart and reused window ID
coverage, mixed-scale summon, theme captures and six controller profiles.
The policy cases cover ambiguous matches and bounded pending claims.
The live cases cover literal launch, toggle coalescing, matching refusals,
missing executables, placement and focus return.

#223 combines the same controller profiles with compositor-free keyboard
and pointer actions, disappearing-window and stale-target coverage,
producer teardown, virtualized collection checks and theme captures.
The mixed-output scene enforces the refresh and resource guards while
the open overview follows committed topology. The thumbnail decision
completes the optional capture evaluation for this release.
