# R1 source and native locale acceptance for #45

This checkpoint resolves the source and representative UI checks in the
[shipped UI manifest](VERIFICATION-2026-11-29-R1-SHIPPED-UI-LOCALE-MANIFEST.md).
It reuses the existing catalog, Slate bootstrap and controller-menu evidence.
Reviewed translations, manuals and config-comment exports belong to #80.

## Fixed strings and source dispositions

FvwmIdent now localizes fixed headings and descriptive values. Seven installed
Forms and six installed Scripts mark their fixed labels. Pinboard context
actions use the same native localized-label command as the live Slate menus.
Reversing the markers and their explanatory lines reproduces all thirteen
example files byte for byte.

Fresh extraction emits 361 active IDs. All eleven catalogs contain them.
The template retains 64 legacy IDs for compatible configuration lookups.
This batch adds 181 entries per catalog. Twenty-four archived entries across
eight catalogs were reactivated as fuzzy drafts. The other entries use source
fallback until reviewed. Both msgfmt modes passed for all eleven, and every
default compiled catalog matches the previous bytes.

| Manifest rows | R1 disposition and impact |
| --- | --- |
| Core, built-in fallback config, Slate, optional Lucide example and desktop entries | Core gettext, Slate panel/menus and live fixed menu labels are cataloged. Built-in IDs, user/client data and actions remain literal. Remaining built-in/help text, optional Lucide captions, and desktop-entry descriptions use English source until #80. |
| Form, Script, installed examples and repository reference examples | Cataloged seven Form and six Script additions alongside existing XDG/Script labels. Escaped-quote help, malformed legacy Desktop sample lines, fixed-format timeout messages and reference/demo labels use source until #80. Choice tokens, paths, actions and pipe-delimited values remain literal. |
| Pager, Buttons, Ident, IconMan, Pinboard, Tray, Notify | Pager labels and Slate buttons reuse accepted lookup. Fixed Ident headings and Pinboard context captions are cataloged. Client/tray/notification text and pin labels remain data. Remaining status text uses source until #80. |
| Animate, Auto, Backer, Event, MFL, Perl, Rearrange | These workers and adapters have no independent text UI. Operator/configuration diagnostics retain source wording until #80. Protocol replies and script values remain data. |
| FvwmDesktop, browser, pinboard, menu generators and Prompt | Cataloged labels keep fallback. Other dialog text, composed statuses, fixed helper labels and CLI help use source until #80. This limits translation breadth while retaining actions, requests and results. XDG desktop-entry values use the application's locale data. |
| FvwmCommand, clipboard, session, Script helper, desktop worker and other installed helpers | Preserve literal data and command syntax. Fixed diagnostics and help use source until #80. |

The inherited manifest identifies each producer and its data boundary. This
table records the #45 disposition for those producer families. The source
fallback rows especially matter for the browser, session/settings Forms and
module help. Users can operate those surfaces in English while #80 provides
their reviewed local-language wording. Catalog review must never translate
client-supplied paths, queries, application names or provider fields.

## Native X11 checks

The retained ARM64 Ubuntu build compiled the changed core and modules and
staged all eleven catalog files in a private destination. Unchanged paths
reuse the [installed lookup evidence](VERIFICATION-2026-11-29-R1-CATALOG-RECONCILIATION.md)
and [live menu checks](VERIFICATION-2026-11-29-R1-LIVE-MENU-LOCALE.md).

- Shipped examples ran with English fallback and an isolated synthetic UTF-8
  catalog. Enlarged Talk Help text expanded the Form from 527 to 637 pixels.
  FvwmIdent expanded from 265 to 409 pixels. The Script Quit window kept its
  400-pixel layout and showed the translated title.
- The real-X draw probe confirmed two CJK characters absent from the primary
  DejaVu face render with distinct fallback ink. Two Georgian characters
  also rendered distinct ink. The mixed Arabic/FvwmForm string retained the
  Latin token after bidi conversion and painted ink at the measured size.
  The test guest supplied Noto Sans CJK.
- FvwmForm's local Xlib Compose fixture passed an accented UTF-8 commit
  and cancellation on field change, End navigation, restart, Escape,
  focus loss and hiding. The existing long-field paste/edit, redraw and
  neighbor invariants passed. The final binary also passed the existing
  keyboard-input fixture in the C locale through legacy lookup.

Visible preedit, external-IME behavior, richer shaping and grapheme editing
across consumers remain under #54. This checkpoint qualifies the selected
locale and input scenarios on ARM64 Linux Xvfb and reuses previous
six-target evidence for unchanged paths. The new Form path and translated
example layouts receive BSD runtime and physical-input coverage at the
broader qualification checkpoint. Full installed language checks remain #80.
