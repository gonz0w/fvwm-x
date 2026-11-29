# R1 catalog reconciliation for #45 and #80

The eleven shipped catalogs now contain every message ID emitted by the
current `po/POTFILES.in` extraction. The template contains 116 actively
extracted IDs and 67 historical IDs retained for existing configurations
that use `$[gt.*]`. This comparison covers the marked inputs in POTFILES.

- Updated XDG icon help to describe the shipped provider and removed the
  obsolete Python/ImageMagick instructions. All eleven catalogs contain
  three draft translations for the revised help.
- Restored the pager's existing `Desk %d` and `D%d` IDs to the nine catalogs
  missing them. Georgian and Ukrainian keep their existing translations.
  The nine long labels have review drafts. The nine short labels use the
  source fallback pending review of compactness and layout.
- All 42 new drafts are fuzzy. Default `msgfmt` compilation produced
  byte-identical MO files to the baseline for all eleven languages. Both
  default and explicit fuzzy compilation passed format checks for every PO.

On the retained ARM64 Linux build, the five translation-maintenance tests
and five NLS build tests passed. The NLS fixture now supplies the core
runtime dependency list referenced by the production Meson fragment.
The NLS-enabled FVWM core built incrementally and the tagged Meson install
staged all eleven catalogs in a private destination. Installed catalog bytes
matched fresh compilation for each language. A direct gettext control and
the FVWM core under Xvfb agreed on the pager lookup for all eleven
languages. Georgian and Ukrainian returned their existing translations
and the others fell back to the source. FVWM also returned the source help
text in all eleven cases, as expected for fuzzy drafts. The runtime probes
used a non-C UTF-8 locale with per-language `LANGUAGE` and an unquoted
`LocalePath` pointing to the private install.

The earlier [NLS adoption checkpoint](VERIFICATION-2026-10-11-I18N-ADOPTION.md)
records the prior platform coverage. This batch did not repeat that matrix.
Rendered text, layout, fonts, bidi and input remain open, along with review
of translated wording and coverage of newer controller and Slate surfaces.
Manual and configuration-comment localization and final installed
verification across the release targets remain part of #80.
