# R1 workspace, pinboard and configuration translation drafts for #80

This batch extends the [desktop-action drafts](VERIFICATION-2026-11-29-R1-LOCALIZATION-DESKTOP-ACTIONS.md)
across the same eleven catalog locales. The [review workflow](VERIFICATION-2026-11-29-R1-LOCALIZATION-REVIEW-BATCH.md)
covers private previews. All new wording awaits fluent review.

| Component | Additions per locale | Checks |
| --- | --- | --- |
| Workspace and pinboard UI | 19 labels for window actions, numbered workspace destinations and the desktop pinboard. | Both gettext modes passed. All 209 additions appeared only in explicit fuzzy builds. The eleven default catalogs matched main byte for byte. |
| FvwmAuto manual | Four entries for the NAME description, notes and author prose, completing the 17 selected prose drafts. | All eleven detached roff and HTML previews rendered in disconnected ARM64 Ubuntu. The six command blocks, inline option tokens and the man-page name stayed intact. The tracked fuzzy catalogs retained English fallback. |
| Shipped config comments | 17 additional comments for menus, panel placement, forms, bindings and desktop behavior, completing the 28-comment manifest. | All eleven detached exports changed only the selected full-line comments. Original commands, continuations, colors, key references and non-comment bytes were preserved. |

Review the window roll-up action in context and check the distinction between a
pinboard shortcut and the file or folder it refers to. Keep workspace numbers
and the config-command tokens literal. Manual review uses the unchanged
AsciiDoc page structure, synopsis and examples. The existing reviews of native
lookup, fallback and layout remain applicable to the unchanged defaults.

The manual workflow used the same po4a and Asciidoctor versions as the prior
checkpoint. The known po4a wrapper deprecation warning remains. Gettext,
20 focused maintenance tests and repository checks passed.

All 361 active UI IDs remain present in every catalog. Each catalog now has
between 177 and 282 empty active entries, with a separate fuzzy review queue.
The selected config comments and FvwmAuto prose are ready for language review.
Other manuals and configuration sources, fluent approval, approved theme
layouts and the offline release installs remain open under #80.
