# R1 desktop actions and configuration translation drafts for #80

This batch adds the same review slice to all eleven locales in
`po/LINGUAS`. It builds on the [review workflow](VERIFICATION-2026-11-29-R1-LOCALIZATION-REVIEW-BATCH.md)
and the [first shared drafts](VERIFICATION-2026-11-29-R1-LOCALIZATION-FIRST-LANGUAGES.md).
Prior draft wording stays intact. Fluent review is pending for the new entries.

| Component | Scope per locale | Verification |
| --- | --- | --- |
| Slate UI | 21 fixed system, sound, session and settings labels. | Gettext format checks passed in default and fuzzy modes. Each of the 231 added drafts appeared only in explicit fuzzy builds. All eleven default compiled catalogs match main byte for byte. |
| FvwmAuto manual | Seven additional invocation warnings and example introductions, for thirteen prose drafts per locale. | Detached roff and HTML previews passed on disconnected ARM64 Ubuntu for all eleven. The thirteen drafts appeared in each preview, while the fuzzy catalog left them on English fallback. Six literal command blocks were identical, and inline option, command and file tokens were preserved. |
| Shipped config comments | Eight additional comments about startup colors, colorset roles, layout, workspaces and controls. | Fresh exports changed only the eleven selected comment lines per locale, including the three earlier introductions. Seventeen selected comments still use English fallback. All unselected bytes, role numbers and literal names were preserved. |

When reviewing the UI labels, distinguish restarting FVWM from rebooting
the host. Docking profiles describe monitor setups. Tray settings are for
the notification area, and the sound status refers to availability of its
control service. Menu command targets and catalog keys remain unchanged.

The manual preview clears fuzzy flags only on a private copy before rendering
the same localized AsciiDoc into roff and HTML. The original draft retains its
flags. The exporter uses selected comment IDs and the reviewed source hashes,
with no edits to either shipped config. Gettext, the 20 focused maintenance
tests and repository checks passed. The offline manual tooling continues to
report the known po4a wrapper deprecation warning.

The 361 active UI IDs are still present in all eleven catalogs. Compiled
non-fuzzy counts are unchanged, ranging from 4 to 116 active entries per
locale. They are not a substitute for a fluent review record. Untranslated
active entries now range from 196 to 301 per locale, with additional wording
in the fuzzy queue. Existing [runtime evidence](VERIFICATION-2026-11-29-R1-LOCALE-CLOSEOUT.md)
still applies to the unchanged defaults. Complete wording coverage, fluent
review, reviewed themes and locale behavior, and the required offline release
installs remain under #80.
