# R1 XFontStruct clip fallback

[#210](https://github.com/gonz0w/fvwm-x/issues/210) previously qualified
XFontSet and Xft clipping in [PR352](VERIFICATION-2026-11-03-DRAWING-GLYPHS.md).
The fallback probe there loaded XFontSet and left the older XFontStruct
branch unobserved. This test-only patch, based on PR428
`e9f60bd765bad000a6fbc455db34bf9140785d2e`, refuses fontset creation in
one probe process so the real loader and renderer use XFontStruct. The
assertion checks that exact backend. The control runs delegate to the
real XCreateFontSet.

All three Meson registrations passed with GCC on Ubuntu 24.04 Linux
ARM64 in a local Docker/Linuxkit guest, using private Xvfb displays.

| Test | Observed rendering backend | Render extension |
| --- | --- | --- |
| `flocale-clip-xvfb` | XFontSet and Xft | On |
| `flocale-clip-fallback-xvfb` | XFontSet | Off |
| `flocale-clip-core-font-xvfb` | XFontStruct | Off |

Each case checks visible clipped ink, restoration of the descriptor,
subsequent unclipped drawing, zero requests for an empty rectangle or a
failed region allocation, and zero X errors. Each fixture retired its
owned children. The probe binary SHA-256 was
`bf6c3593a1944ae5be8bdbc76addf75ed2f67884b3d9f8f025a4fcfa12f75400`.

Two configurations stopped before compilation. The first lacked Go on
PATH. The second found Go and refused the system libpng 1.6.43. A
recorded third configuration selected the image's preinstalled Go and
libpng 1.6.59 prefix. It built only the native probe and its dependencies
and ran the three cases offline. It installed zero packages. The
disposable container was verified stopped after evidence export.
The local batch directory `drawing-core-fallback`, alongside the isolated
`source` checkout, retains both failures, the successful build log and
all three receipts. The successful Meson test log SHA-256 was
`f455b6993b3b4161d5616c9beaf75405cc897c97b4fc7514bc9188ca252665e0`.

Reuse [PR276 mixed-scale evidence](VERIFICATION-2026-10-27-VIEWPORT-SCALE.md)
and [PR367 native Form paint evidence](VERIFICATION-2026-11-07-NATIVE-LAYOUT-CLOSEOUT.md)
within their recorded scope. This checkpoint adds XFontStruct fixture
coverage. Supported profiles, request costs, pending-resource behavior
and physical hardware retain their existing acceptance.
