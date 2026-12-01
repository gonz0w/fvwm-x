# Shaping candidate: first BSD target and platform costs

Owner #54; base merged PR424 `09f75110f`, branch
`codex/r1-shaping-platform-cost`. This bounded checkpoint adds FreeBSD ARM64
candidate qualification, five same-workload samples per ARM64 environment and
specified installed-package/ELF costs. Production shaping adoption remains
**deferred**. No renderer, installed dependency/default, configuration or consumer
was changed. #57 stays closed; hardware #79/#222 stays flagged; #43/#80 stays parked.

The [machine receipt](VERIFICATION-2026-12-01-SHAPING-PLATFORM-COST.json) pins
sources, binary/font identities, raw metrics, closure graphs and retained inputs.
It is the detailed record behind the rounded table values below.

## Executed scope and reuse

| Profile | Actual environment and result |
| --- | --- |
| Linux ARM64 | Ubuntu24.04 ELF under Docker/Linuxkit6.12.76 on the macOS ARM64 host; GCC13.3.0, PangoXft1.52.1, Xft2.3.6, Fontconfig2.15.0. Five cost samples and current specified cost collection pass. Prior three-scene candidate checks and scoped sanitizer retained. |
| FreeBSD ARM64 | FreeBSD15.1-RELEASE-p4 under QEMU HVF/host CPU on macOS ARM64; Clang19.1.7, PangoXft1.57.1, Xft2.3.8, Fontconfig2.17.1. Ordinary/200% candidate scenes, five cost samples and specified native cost collection pass. |
| Linux AMD64 | Not run in this batch. |
| FreeBSD AMD64 | Not run in this batch. |
| OpenBSD8.0 AMD64 | Not run in this batch. |
| OpenBSD8.0 ARM64 | Not run in this batch. |

Both profiles use real Xvfb and the same candidate source, frozen18 workload,
eight edit oracles and exact DejaVuSans bytes, SHA256
`ae7b7855e115a5966d8b1b3f80f254ccc117ec86f9965e202ee2940453837280`.
Their library/compiler/platform identities differ and remain explicit. The
packaged FreeBSD font has a different hash, so private Fontconfig configurations
select the retained common font on both new profiles. System fonts/defaults were
not changed. This is controlled-font evidence, not complete fallback coverage.

FreeBSD's first compile fails Clang's sometimes-uninitialized warning at the
probe's guarded edit position. Explicitly zero-initializing the two local records
fixes the diagnosed warning; assertions and Werror remain. The retained-run API,
shaping/edit algorithms and production code are unchanged. Corrected build and
native checks pass. Lead inspected both exported BSD scenes: readable combining,
Arabic/Hebrew and 200% text, actual wrap/ellipsis, and the known missing-glyph boxes.
Full long-paragraph visibility is not asserted in the clipped fixed atlas.

Reuse [PR424 candidate evidence](VERIFICATION-2026-12-01-SHAPED-RUN-CANDIDATE.md),
production Flocale/grapheme checks and the [IME/AT-SPI completion](VERIFICATION-2026-12-01-NATIVE-CONTROL-ACCEPTANCE.md)
at their exact scope. No production Form/IME/assistive, sanitizer, eight-backend
comparison or full default-X/install matrix was repeated. The BSD scenes remain
programmatic candidate edits and pixmap painting, not a shipped editable widget.

## Repeated whole-process observations

Five fresh children per profile execute the identical ordinary16px dark scene:
18 layouts, eight edits, geometry assertions, actual Xft paint/sync/readback,
PPM serialization/output and teardown. The unchanged small fork/exec launcher
isolates child rusage from the Python parent's historical RSS floor. Each metric
record, source/input hash and output is retained. No candidate cost sample failed.

| Profile | Whole elapsed ms min / median / max | Total CPU ms median | Peak RSS bytes median |
| --- | ---: | ---: | ---: |
| Linux ARM64 | 35.516 / 36.793 / 36.911 | 34.687 | 27,172,864 |
| FreeBSD ARM64 | 71.229 / 80.304 / 100.845 | 73.422 | 30,134,272 |

CPU totals are summed per child before taking the median. These are observations
of one export/edit workload in two virtualized environments, with different
libraries, compilers, libc, kernel accounting and filesystems. The host is shared;
no host-load isolation or cold-OS/cache flush is claimed. Both font/file caches
were prepared before sampling: BSD native qualification and one Linux unmeasured
owned-Xvfb preparation. Do not rank text engines or OS performance from this table,
subtract the launch control, or call it startup-only/interactive latency. Idle
wakeups, allocations, cold startup and complete same-workload alternative-engine
costs remain unmeasured.

The first FreeBSD control fails before sampling because /bin/true is absent.
Source/log diagnosis shows exec ENOENT/exit127; resolving and hashing the existing
external true fixes only that fixture path. The fresh five-sample directory
passes. Its very short true control reports zero ru_maxrss: that is a kernel
observation, not zero resident memory. Linux preparation initially refused an
absent DISPLAY before painting; the existing owned-Xvfb driver supplied the one
corrected preparation. Original diagnostics and the failed control remain retained.

## Package, runtime-file and build costs

These are installed metadata snapshots and actual resolved ELF files. The
reference is the named native Form ELF in each retained environment, never the
scalar toy. Linux uses the accepted enabled Form (`6ac6232b...`); FreeBSD uses
its warm-image default Form (`efc6e7ad...`). They are different retained feature/
build profiles, not equivalent executable replacements. Their full hashes and
loader records are pinned. Negative candidate executable-size deltas do not
represent a production saving: no baseline code or feature was removed.

| Observed bytes | Linux ARM64 | FreeBSD ARM64 |
| --- | ---: | ---: |
| Candidate resolved runtime files | 14,544,592 | 15,373,240 |
| Native baseline resolved runtime files | 12,158,312 | 7,890,296 |
| Additional candidate runtime-file set | 7,845,496 | 8,003,064 |
| Full candidate package-root closure | 45,867,008 | 430,376,713 |
| Full named baseline package-root closure | 40,741,888 | 38,691,475 |
| Additional candidate package set | 10,520,576 | 394,509,193 |
| Specified development/build roots | 425,852,928 | 418,427,697 |
| Build roots including actual cc owner | 425,852,928 | 577,076,343 (derived offline) |

Package and ELF bytes are separate and must not be added. Package-set differences
are relative to the specified binary's closure, not incremental disk usage for
this already provisioned OS or an installation/download forecast. In particular,
the FreeBSD closure includes coarse FreeBSD-runtime and Python-related packages;
that does not mean Python is loaded into the candidate or that the base OS must
be newly installed. Different package granularity prevents footprint rankings
across distributions. Unowned generated executables and private files retain
actual file bytes separately rather than being counted as free.

The FreeBSD compiler-inclusive row is an offline derivation from the frozen
native package database plus the recorded actual cc owner, FreeBSD-clang. No
VM restart or replacement native observation was used. Original build roots and
compiler record remain unchanged. These are complete for their specified installed
root sets, not the full compiler/SDK/upstream-source build, offline distribution,
upgrade or installed-consumer contract. Incremental build cost lacks a qualified
baseline build profile and remains unavailable. FreeBSD licenses are installed
package metadata; Linux retains bounded distribution copyright documents.

Linux runtime closures already pass the original strict collector. Its first
build closure is partial because historical Debian policy does not resolve
virtual Provides. The new collector subclasses that policy without rewriting
historical results: it admits only a unique installed matching provider, checks
architecture and a declared provided version when required, and leaves ambiguous,
incompatible or unsupported cases partial. Nine pure tests and one affected
native Linux recollection pass; 21 selected Provides edges are recorded. The
original partial receipt is retained. FreeBSD's earlier collector hash remains
its actual executed source; the later Linux-only resolver does not relabel it.
The rule follows [Debian Policy Provides](https://www.debian.org/doc/debian-policy/ch-relationships.html#virtual-packages-provides);
FreeBSD fields follow [pkg-query](https://man.freebsd.org/cgi/man.cgi?manpath=freebsd-release-ports&query=pkg-query&sektion=8).

Offline reconciliation with the old Linux comparison finds35 shared resolved
paths with identical SHA256s and no changed shared files. The remaining path is
old private libpng16.so.16.59.0 versus current distro libpng16.so.16.43.0. Native
Form still resolves the private library; the standalone candidate resolves the
distro library. The package and file ledgers preserve both provenances. This is
not a vendor patch/vulnerability assertion or a rerun of the old eight backends.

## Retention, review and next boundary

A new owned FreeBSD child was created only after checking all seven backing
identities, firmware, known-hosts, no active backing writer, port and host reserve.
It stopped after successful guest shutdown with no forced termination; all
parent size/mtime/inode identities stayed unchanged. The detached controller
observed process exit but did not collect a numeric QEMU exit status. The child allocates58,982,400bytes and remains retained. The owned
Linux container also stopped after verified export (writable layer835,018,752bytes).
The two owned environments ran sequentially; unrelated labs were untouched.

All269 raw files (87,889,097bytes) were exported and SHA256-verified, with original
source/diagnostic inputs and derived records retained under
`builddir/codex-2026-11-29/r1-ime-isolation/shaping-platform-cost`. Evidence stays
below128MiB; no cleanup, image/package download or package mutation was selected.
Repository/static checks and nine synthetic tests pass. Separate final review,
signed Cam author/DCO and exact canonical head/tree verification gate merge.

The retained candidate now has scoped Linux ARM64 and FreeBSD ARM64 evidence.
Four target rows, real consumer integration, font-loss/mixed text/icon/input
coverage and complete adoption costs remain #54 work. This checkpoint selects
no production engine or optional consumer migration and closes no issue.

Delivery and exact integration review/signature/merge record: [PR425](https://github.com/gonz0w/fvwm-x/pull/425).
