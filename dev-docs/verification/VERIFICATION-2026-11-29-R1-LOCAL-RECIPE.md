# R1 local verification recipe closeout

The [candidate recipe](../ci/R1-LOCAL-VERIFICATION.md) is the #17 handoff to
#5 and #79. It uses the existing source archive, asset, native build,
default-X and review entry points. No production source or build default
changed.

The source archive control ran on clean main at
`b9aeb16d3126de767d51616c37fbb172bc8d596d`. Its recorded epoch was
1795961958. The 24,958,526-byte archive and generated manifest agree on
SHA-256 `9dc3054213a3c29be1f7b7a7a576dd23710f2b67265fa77158cd081a9d57a430`.
The offline PNG preflight verified the retained locked input and published
its manifest. The same invocation using a fresh empty cache returned
nonzero and published no output.

| Local controls | Passed |
| --- | ---: |
| Asset identity, offline refusal and publication | 23 |
| QEMU source admission, result capture and teardown | 41 |
| Native gate command, staging and failed-build/test controls | 8 |
| Linux/BSD verification profile selection | 2 |
| Resource-report identity and missing metric handling | 10 |
| Source inventory and archive identity | 15 |
| Default-X staged paths, identity and failure retention | 26 |

The positive provider and failure controls remain linked in the
[asset preflight record](VERIFICATION-2026-10-13-CI-ASSETS.md),
[QEMU provider record](VERIFICATION-2026-10-13-QEMU-PROVIDER.md) and
[native client profile record](VERIFICATION-2026-10-12-CI-PROFILES.md).
Current installed-product evidence includes the [ARM64 batch](VERIFICATION-2026-11-11-DOCKING-NATIVE.md),
[AMD64 Ubuntu and OpenBSD distinction](VERIFICATION-2026-11-13-DOCKING-AMD64-TAIL.md)
and [OpenBSD default-X continuation](VERIFICATION-2026-11-13-DOCKING-OPENBSD-AMD64.md).
The OpenBSD report retains both the initial worker failure and passing
continuation. The [workspace resource checkpoint](VERIFICATION-2026-11-29-WORKSPACE-PLATFORMS.md)
retains the missing-data failure and successful correction. These passes
are scoped to their recorded sources, profiles and fixtures.

R1 #5 still needs its combined frozen candidate. R1 #79 still needs the
maintainer verdict and all required product acceptance. Physical docking
remains under #222.
