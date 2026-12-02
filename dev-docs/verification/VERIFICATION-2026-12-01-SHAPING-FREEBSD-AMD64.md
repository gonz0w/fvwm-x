# Retained shaping candidate on FreeBSD AMD64

This #54 checkpoint adds FreeBSD 15.1-RELEASE-p4 AMD64 under QEMU TCG
on macOS ARM64. The guest used Clang 19.1.7, PangoXft 1.57.1, Xft 2.3.8
and Fontconfig 2.17.1. The source, 18-case workload and pinned DejaVu Sans
font match the FreeBSD ARM64 sampling inputs byte for byte.
Both ARM64 profiles retain their prior evidence.
[ARM64 checkpoint](VERIFICATION-2026-12-01-SHAPING-PLATFORM-COST.md)

The Xvfb probe passed at 16 and 32 pixels, including all eight edits,
combining-mark hit testing, bidi caret order, wrapping and ellipsis. Inspection
confirmed readable combining, Arabic and mixed Hebrew text. The pinned font
still yields missing-glyph boxes for emoji and several scripts. The atlas
intentionally clips the long wrapping case.

Five ordinary-scene processes took 1.619–1.703 seconds wall time with a median
of 1.646 seconds. Median total guest CPU was 1.627 seconds and median peak
RSS was 30,638,080 bytes. The workload includes paint, X readback, PPM
output and teardown. The TCG profile supports reproducibility and functional
qualification. Its timings do not establish native AMD64 performance,
interactive latency or an engine ranking.

| Installed metadata and loader observation | Bytes |
| --- | ---: |
| Candidate package closure | 431,525,868 |
| Retained native Form package closure | 39,029,039 |
| Candidate package set absent from that baseline closure | 395,151,496 |
| Candidate resolved runtime file set absent from that baseline | 8,027,760 |
| Specified development roots including FreeBSD-clang | 587,043,220 |

Package totals use the guest's installed graph. They include coarse base
packages and measure a different quantity from the resolved ELF files.
Actual installation deltas and complete build and upgrade costs remain open.
The machine receipt identifies both executables and preserves the package
roots, hashes, individual samples and file inventory.
[Machine receipt](VERIFICATION-2026-12-01-SHAPING-FREEBSD-AMD64.json)

Preflight initially stopped because the historical writable EFI digest
differed from the current file. A previous successful grapheme run used
that file writable. The successful attempt used a verified private copy
and checked the pinned code firmware, disk chain and SSH host identity.
All 31 guest artifacts totaling 44,377,449 bytes were verified before
shutdown. The guest shutdown returned zero, the process exited, and the
backing disks and original EFI variables stayed unchanged. The detached
controller did not collect a numeric QEMU exit status.

Linux AMD64 and both OpenBSD architectures remain open, along with real
consumer and font qualification and full adoption costs. Hardware #79/#222
stay flagged and #43/#80 stay parked.
