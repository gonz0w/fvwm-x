# R1 language inventory for #80

This inventory records the source state at `41f44efe1`, following #45's
closure. The [shipped UI producer manifest](VERIFICATION-2026-11-29-R1-SHIPPED-UI-LOCALE-MANIFEST.md)
identifies the installed UI surfaces, data boundaries and representative
locale checks. The current inventory below describes catalog state and
documentation sources. It does not establish language review, translated
manuals or completed #80 acceptance.

## UI catalog status

A fresh `tools/maintenance/translations.py pot` extraction of `po/POTFILES`
contains 361 active message IDs. The maintained template has 425 IDs,
including 64 retained historical IDs. All eleven catalogs contain all
active IDs. Counts below use `msgconv --to-code=UTF-8` and
`msgattrib --no-wrap --no-obsolete`, with `--translated --no-fuzzy`,
`--only-fuzzy` and `--untranslated --no-fuzzy` for status. Counting is by
message ID and context, not bytes, lines or occurrences.

A translated non-fuzzy entry is included by the default compiler. A fuzzy
entry or an empty entry uses the source fallback in the default build.
The existing catalogs do not record fluent-review status for each entry.
None of these columns represents a count of reviewed translations.

| Locale | Active non-fuzzy | Active fuzzy | Active empty | Active absent | Historical non-fuzzy | Historical fuzzy | Historical empty | Historical absent |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| ar | 4 | 12 | 345 | 0 | 2 | 11 | 50 | 1 |
| da | 76 | 26 | 259 | 0 | 11 | 19 | 33 | 1 |
| de | 76 | 26 | 259 | 0 | 11 | 19 | 33 | 1 |
| es | 62 | 11 | 288 | 0 | 8 | 10 | 45 | 1 |
| fr | 77 | 25 | 259 | 0 | 11 | 19 | 33 | 1 |
| ka | 116 | 3 | 242 | 0 | 64 | 0 | 0 | 0 |
| ru | 51 | 13 | 297 | 0 | 2 | 13 | 48 | 1 |
| sv_SE | 51 | 13 | 297 | 0 | 2 | 13 | 48 | 1 |
| uk | 116 | 4 | 241 | 0 | 64 | 0 | 0 | 0 |
| zh_CN | 50 | 13 | 298 | 0 | 2 | 12 | 49 | 1 |
| zh_TW | 111 | 10 | 240 | 0 | 62 | 1 | 0 | 1 |

Historical absence denotes a retained template key that is absent from that
PO, which falls back to the source. The #45 acceptance concerns the active
marked set. Existing user configurations can still refer to historical keys.

### Marked UI component counts

Each cell is non-fuzzy / fuzzy / empty. The component's active total appears
in its heading. Counts group fresh extraction references with `msggrep
--location` and can overlap when one ID appears in multiple components. They
do not include the unmarked producer text and data dispositions recorded in
the #45 manifest.

| Locale | Core 8 | Default 40 | Controller 39 | Pinboard 10 | Form 117 | Script 112 | Pager 2 | Ident 60 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| ar | 4/1/3 | 0/3/37 | 0/0/39 | 0/0/10 | 0/8/109 | 0/3/109 | 0/1/1 | 0/0/60 |
| da | 6/2/0 | 1/3/36 | 0/0/39 | 0/0/10 | 27/21/69 | 46/3/63 | 0/1/1 | 0/0/60 |
| de | 6/2/0 | 1/3/36 | 0/0/39 | 0/0/10 | 27/21/69 | 46/3/63 | 0/1/1 | 0/0/60 |
| es | 6/2/0 | 1/0/39 | 0/0/39 | 0/0/10 | 13/9/95 | 46/0/66 | 0/1/1 | 0/0/60 |
| fr | 6/2/0 | 2/2/36 | 0/0/39 | 0/0/10 | 28/20/69 | 46/3/63 | 0/1/1 | 0/0/60 |
| ka | 8/0/0 | 4/0/36 | 0/0/39 | 0/0/10 | 62/3/52 | 48/0/64 | 2/0/0 | 0/0/60 |
| ru | 6/2/0 | 1/3/36 | 0/0/39 | 0/0/10 | 2/8/107 | 46/3/63 | 0/1/1 | 0/0/60 |
| sv_SE | 6/2/0 | 1/3/36 | 0/0/39 | 0/0/10 | 2/8/107 | 46/3/63 | 0/1/1 | 0/0/60 |
| uk | 8/0/0 | 4/1/35 | 0/0/39 | 0/0/10 | 62/3/52 | 48/0/64 | 2/0/0 | 0/0/60 |
| zh_CN | 5/2/1 | 1/3/36 | 0/0/39 | 0/0/10 | 2/8/107 | 46/3/63 | 0/1/1 | 0/0/60 |
| zh_TW | 6/2/0 | 4/0/36 | 0/0/39 | 0/0/10 | 60/7/50 | 48/1/63 | 0/1/1 | 0/0/60 |

Core selects `fvwm/*`, Default selects `default-config/*`, Controller
selects the two `internal/desktopcontroller/*` and `desktopsettings/*`
source groups, and Pinboard selects `cmd/fvwmpinboard/*`. Form, Script,
Pager and Ident select their corresponding `modules/` source groups.
Script references are under `modules/FvwmScript/Scripts/*`.

## Manual and configuration sources

`tools/maintenance/manuals.json` lists 31 base page names and three split
pages. `doc/meson.build` uses those lists, creates split includes from
`doc/fvwm3_manpage_source.adoc`, installs man pages when `mandoc` is
enabled, and derives optional HTML from the same sources when `htmldoc`
is enabled. Tags on individual pages control selected component installs.

| Group | Page or source names requiring localized-source coverage |
| --- | --- |
| Core manual | `fvwm3`, `fvwm3all`, and the generated `fvwm3commands`, `fvwm3menus`, `fvwm3styles` |
| Native module manuals | `FvwmAnimate`, `FvwmAuto`, `FvwmBacker`, `FvwmButtons`, `FvwmEvent`, `FvwmForm`, `FvwmIconMan`, `FvwmIdent`, `FvwmMFL`, `FvwmNotify`, `FvwmPager`, `FvwmPerl`, `FvwmRearrange`, `FvwmScript`, `FvwmTray` |
| Desktop, clients and helpers | `FvwmCommand`, `FvwmDesktop`, `FvwmPrompt`, `fvwm-menu-desktop`, `fvwm-menu-directory`, `fvwm-menu-xlock`, `fvwm-session`, `fvwm-clipboard`, `fvwm-perllib`, `fvwm-root`, `fvwm-native-settings`, `fvwm-settings-portal`, `fvwm-file-browser`, `fvwm-pinboard` |
| Default config | `default-config/config`, `default-config/desktop.fvwm` and optional generated `lucide-menus.fvwm` from `lucide-menus.fvwm.in` |
| Form and Script samples | The installed lists in `modules/FvwmForm/meson.build` and `modules/FvwmScript/meson.build`, including the generated `FvwmScript-ComExample` |
| Examples and session entry | Configuration examples in `doc/examples/` and `contrib/xsession/fvwm3.desktop.in` need explicit install/distribution disposition. |

Per-language manual and comment-block totals, translated output, reviewer
identities and accepted source revisions remain unrecorded for all eleven
locales. A prototype is needed to establish those counts. Parsed command and
binding bytes, paths, shell examples and existing user files require the
preservation described in the localization scope.

## Remaining acceptance

- Establish a repeatable, offline PO workflow for the selected UI, manual
  and comment components, including source versions and stale-entry handling.
- Record fluent-review ownership, review provenance and reviewed/remaining
  counts for each locale and component. Fuzzy or generated drafts require
  review before qualifying as completed translations.
- Exercise expanded layouts, Arabic mixed-direction text, Georgian and Chinese
  font/input behavior, and the #54 text/input contract. Reuse the actual
  #45 passes within their recorded scope.
- Render localized roff and optional HTML, verify syntax and examples, and
  qualify clean offline installs on the six release targets. Record missing
  or failed results separately from prior English manual and platform evidence.
