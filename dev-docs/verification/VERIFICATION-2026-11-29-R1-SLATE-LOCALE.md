# R1 Slate localization checkpoint for #45 and #80

The Slate config now sends display strings through the existing FVWM gettext
lookup. The pilot covers the startup panel, bootstrap menus, window menu, and
Search and Run forms together. Actions, bindings, command and module IDs, and
input-variable syntax keep their original bytes. The panel and Form strings
defer lookup until the last expansion so a translated dollar expression stays
literal. User configs keep the existing `$[gt.*]` lookup.

All 47 marked labels represent 40 distinct message IDs. The template and
eleven catalogs gained 36 IDs each. The resulting extraction has 154 active
IDs, all present in every catalog. Ukrainian's archived `Run` wording is a
fuzzy candidate. New IDs otherwise use the source fallback. Default and
explicit fuzzy `msgfmt --check` passed for all eleven catalogs. All default
compiled MO files match main byte for byte. The five translation-tool unit
checks passed. Removing the markers and the two expansion comments reproduces
main's config bytes exactly.

## Focused native X11 check

A retained ARM64 Ubuntu build reconfigured for NLS built the core, MFL,
FvwmButtons and FvwmForm, then staged all eleven catalogs with the Meson
`i18n` install tag. The config and catalog overlay matched the reviewed
source bytes. The Xvfb fixture used the actual Slate config, with the
background controller suppressed so the bootstrap labels stayed visible.

- English fallback and Georgian opened both native Forms. The Georgian
  Cancel label came from the installed catalog and retained its Escape
  binding.
- A fixture-only UTF-8 catalog substituted both Form titles and prompts.
  The native panel's config packet retained the literal `$[desk.n]` in
  the translated startup label and kept `Action SlateLauncher`.
- The bootstrap launcher opened in all three cases. Its measured window
  width was 171 pixels with English fallback and Georgian, and 358 pixels
  with the extended fixture label.

Earlier fixture attempts failed on the Form alias packet spelling, the
menu window observer's override-redirect assumption, and a race while
enumerating retiring Forms. The final observer used mapped windows and
kept both Forms open until teardown. The report covers the affected config
paths and does not claim language, typography, input or release
qualification. The previous platform results were reused.

## Modern desktop surface inventory

These rows identify the installed producers and their disposition for this
checkpoint. Controller-created content and neighboring components still need
individual message inventories before #45 can close.

| Surface | Source to inventory | Disposition |
| --- | --- | --- |
| Slate bootstrap Launcher, System, Appearance and Session, window menu, panel, Search and Run | `default-config/desktop.fvwm` | Existing gettext path with source fallback. |
| Live Launcher, System, Sound and Session menus, status and clock | `bin/FvwmPrompt/internal/desktopcontroller/ui.go`, `bindings.go` and `session_power.go` | #45 follow-up. Live publications replace bootstrap text, and panel updates replace some config captions. |
| Appearance, settings preview, recovery, keyboard map and monitors | `bin/FvwmPrompt/internal/desktopsettings`, `desktopcontroller/native_settings.go` and `docking.go` | #45 follow-up. Keep operation IDs and numeric values separate from UI strings. |
| Palette, overview, workspaces, scratchpads, inspector, notifications and session controls | `bin/FvwmPrompt/internal/desktopcontroller` and `actionpalette` | #45 follow-up. Inventory visible labels, error summaries and Form/Panel text. |
| File browser, jobs and pinboard | `bin/FvwmPrompt/cmd/fvwmfilebrowser` and `fvwmpinboard` | #45 follow-up. User-provided names and paths stay data. |
| Clipboard and session helper | `bin/FvwmPrompt/cmd/fvwmclipboard` and `fvwmsession`, `internal/clipboard` and `sessionowner` | #45 follow-up. User content stays data. |
| Application and directory menu generators, screen lock and Script helper | `bin/FvwmPrompt/cmd/fvwmmenudesktop`, `fvwmmenudirectory`, `fvwmmenuxlock` and `fvwmscriptcom` | #45 follow-up. Distinguish shipped labels from application-provided locale metadata. |
| Interactive Prompt and command helper | `bin/FvwmPrompt/FvwmPrompt.go` and `cmd/fvwmcommand` | #45 follow-up. Classify command metadata and help separately from examples and literal command tokens. |
| Canonical manual sources and shipped config comments | `doc/meson.build`, `doc/*.adoc`, and the installed config/examples listed in `default-config/meson.build` and `doc/meson.build` | #80 follow-up. Localized docs, parsed comment exports and offline install acceptance remain open. |

Remaining native cases include Arabic bidirectional layout and mixed literal
command text, expanded labels, Georgian and Chinese font coverage, and composed
input under the supported X11 setups. Language review and the release target
install matrix remain open.
