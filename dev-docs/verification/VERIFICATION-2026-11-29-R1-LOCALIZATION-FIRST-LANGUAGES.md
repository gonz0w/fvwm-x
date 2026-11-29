# R1 first shared translation batch for #80

The same UI, manual and configuration slices now have draft wording across
Arabic, Danish, German, Spanish, French, Georgian, Russian, Swedish,
Ukrainian, Simplified Chinese and Traditional Chinese. The
[review workflow](VERIFICATION-2026-11-29-R1-LOCALIZATION-REVIEW-BATCH.md)
describes how to prepare detached previews. These drafts need fluent review
before any change to installed language coverage.

| Component | Draft scope | Checks |
| --- | --- | --- |
| Slate UI | Fifteen additional labels per locale for application search, the command form, panel, discovery status and session settings. | Gettext format checks passed in default and fuzzy modes. All 165 new entries appeared only in explicit fuzzy builds. All eleven default binaries matched the previous checkpoint byte for byte. |
| FvwmAuto manual | Six description and invocation entries per locale. The existing French draft is joined by ten new catalogs. | A disconnected Ubuntu ARM64 container rendered all eleven detached previews to roff and HTML. All six prose entries appeared only in the review copy. Six literal command blocks and the inline command and option tokens were preserved for each locale. |
| Shipped config introductions | Three full-line comments per locale. The existing French draft is joined by ten new detached catalogs. | All eleven comment exports differed from the source only on lines 1–3. The desktop config was byte-identical in every export, and 25 selected comments across the two files retained their English fallback. |

Each UI draft retains its source key, placeholders and action identity.
The label for Scratchpads describes temporary windows, and the command
form's environment refers to the user's login environment. Review these
terms in context, including the panel and launcher at enlarged text sizes.
The [native locale checkpoint](VERIFICATION-2026-11-29-R1-LOCALE-CLOSEOUT.md)
continues to apply to the unchanged default artifacts.

Manual previews temporarily clear fuzzy flags in a private copy. The
tracked catalog keeps the flags, and the fallback rendition remains English.
The config previews write to fresh directories from source-validated
comment IDs. The shipped config files and default install targets are
unchanged.

The offline renderer used po4a 0.69 and Asciidoctor 2.0.20, following the
same command sequence as the prior workflow pilot. The documented
po4a wrapper deprecation warning remains. This batch advances a common
slice across eleven locales. Coverage beyond these drafts, fluent review,
localized package placement, reviewed theme layouts and the required
release installs remain open under #80.
