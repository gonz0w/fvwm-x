# R1 shipped UI localization manifest for #45

This manifest freezes the producers selected from `meson.build`,
`bin/meson.build`, `bin/FvwmPrompt/meson.build`, the module Meson files,
`default-config/meson.build` and `doc/meson.build` at merged source
`e9f0be81d`. Feature-controlled installs are included with their condition.
The table gives the current source boundary and disposition for each producer.
A row marked **pending** still needs its fixed user-visible strings inventoried
and routed or an explicit disposition under #45. An entry in a catalog does
not establish a reviewed translation or successful rendering.

**Cataloged** means the maintained extraction includes a marked source or
fixed label, with English fallback for missing or fuzzy translations.
**Data** means the string belongs to a client, user configuration, file,
application metadata, protocol or provider and must retain its identity.
**No UI** identifies an installed process or wrapper without a separate
user-facing window. CLI help and user-visible diagnostics remain pending where
noted. Manuals and configuration-comment translations belong to #80.

## Core and configuration

| Producer | Source and string boundary | Disposition |
| --- | --- | --- |
| FVWM core | `fvwm/fvwm3.c`, `expand.c`, `windowlist.c`, `virtual.c`, `menus.c`, `menucmd.c`; core windows, menus, workspace labels, command diagnostics and client titles | Marked gettext strings and `AddToMenuLocalized` labels are cataloged. Client titles and user-defined menu entries are data. Inventory remaining fixed prompts and diagnostics under #45. |
| Built-in fallback configuration | `fvwm/ConfigFvwmDefaults` | Installed as the default directives. Any fixed presentation text still needs disposition. Default IDs, tokens and actions retain their configured semantics. |
| Slate defaults | `default-config/config`, `desktop.fvwm`, `palettes.json`; bootstrap panel, menus and Search/Run forms | The 47 marked Slate labels are cataloged with fallback. Controller publications replace some bootstrap text. Workspace names, actions and configuration tokens retain their configured values. |
| Optional Lucide menu example | `default-config/lucide-menus.fvwm.in`, installed as `lucide-menus.fvwm` with `-Dlucide-menu-icons=true` | Fixed example captions still need disposition. Icon names, actions and package artwork are data. |
| Installed Form samples and FvwmTalk | `modules/FvwmForm/meson.build`, `modules/FvwmForm/FvwmForm-*`, `FvwmTalk-wrapper.in` | XDGMenu and XDGOptions help markers are cataloged. Form, Capture, Desktop, QuitVerify, Rlogin, RootCursor, Talk and TalkHelp samples and wrapper-generated labels require a fixed-string disposition. Input and user-authored content are data. |
| Installed Script samples | `modules/FvwmScript/meson.build`, `modules/FvwmScript/Scripts/FvwmScript-*` | BellSetup, FileBrowser, KeyboardSetup, PointerSetup and ScreenSetup locale markers are cataloged. BaseConfig, Buttons, Colorset, Date, Find, Quit, ScreenDump, WidgetDemo and the generated ComExample retain pending label inventory. Script-supplied values are data. |
| Installed desktop entries | `contrib/xsession/fvwm3.desktop.in` and `bin/FvwmPrompt/fvwm-file-browser.desktop` | Session entry text and the browser Name, GenericName and Comment need a fixed-string disposition. Exec and MIME entries are data. |
| Repository configuration examples | `doc/examples/` | Reference-only here. Meson does not install this directory. Manuals and translated comment exports remain #80. |

## Native module producers

| Installed producer | Source and string boundary | Disposition |
| --- | --- | --- |
| FvwmForm | `modules/FvwmForm/FvwmForm.c`, `form_input.c`, `list_widget.c` | Form configuration provides titles, text, lists and buttons, with gettext support for quoted text. Configured strings and input are data unless explicitly marked. Fixed module diagnostics remain pending. |
| FvwmScript | `modules/FvwmScript/script.y`, `Instructions.c`, `Widgets/` | Script locale titles and messages use the gettext path when configured. Script-provided values and commands are data. Marked shipped examples are cataloged, other examples remain pending. |
| FvwmPager | `modules/FvwmPager/FvwmPager.c`, `x_pager.c` | `Desk %d` and `D%d` are cataloged with format checks and fallback. User-defined desk labels and window titles are data. |
| FvwmButtons | `modules/FvwmButtons/` | Button titles and actions originate in configuration or the controller. Slate startup labels are cataloged at their producer. Other supplied titles are data. |
| FvwmIconMan | `modules/FvwmIconMan/` | Window names and formats come from clients and configuration. Default title and any fixed diagnostics need disposition. |
| FvwmIdent | `modules/FvwmIdent/FvwmIdent.c` | Fixed property headings such as `Name:` and `Monitor:` are source text and pending. Window property values are data. |
| FvwmPinboard | `modules/FvwmPinboard/` | Native drawing displays the pinboard owner's labels. User paths and labels are data. Any fixed native feedback needs disposition with the Go owner below. |
| FvwmTray | `modules/FvwmTray/` | Tray item labels, icons and tooltips come from applications and providers. Fixed status or failure text needs disposition. |
| FvwmNotify | `modules/FvwmNotify/notify.c` and `notify_model.c`; installed when session D-Bus is found | Notification bodies and application names are data. Fixed server-owned controls and diagnostics need disposition. |
| FvwmAnimate | `modules/FvwmAnimate/` | Effect renderer has no separate text window. CLI/config diagnostics need disposition. |
| FvwmAuto | `modules/FvwmAuto/` | Focus/action worker has no separate text window. CLI/config diagnostics need disposition. |
| FvwmBacker | `modules/FvwmBacker/` | Background worker has no separate text window. CLI/config diagnostics need disposition. |
| FvwmEvent | `modules/FvwmEvent/` | Event/command adapter has no separate text window. CLI/config diagnostics need disposition. |
| FvwmMFL | `modules/FvwmMFL/` | Module transport has no separate text window. Its protocol values are data. User-visible CLI/connection errors need disposition. |
| FvwmPerl | `modules/FvwmPerl/FvwmPerl.in`, `perllib/` | Installed module adapter has no fixed window of its own. Script output and arguments are data. User-visible CLI/adapter errors need disposition. |
| FvwmRearrange | `modules/FvwmRearrange/` | Layout command module has no separate text window. CLI/config diagnostics need disposition. |

## Installed desktop owners and command producers

| Installed producer | Source and string boundary | Disposition |
| --- | --- | --- |
| FvwmDesktop | `bin/FvwmPrompt/cmd/fvwmdesktop/`, `internal/desktopcontroller/`, `internal/desktopsettings/` | Fixed Launcher, System, Sound, Session and selected Appearance menu rows are cataloged by `MenuMessage`. Settings, preview, recovery, palette, overview, scratchpad, workspace, session controls and composed statuses remain pending. Query strings, app names, provider state and errors are data until an explicit fixed-message boundary is defined. |
| fvwm-file-browser | `bin/FvwmPrompt/cmd/fvwmfilebrowser/` | Browser, action, detail and job Form labels and fixed feedback remain pending. Paths, filenames and external app names are data. |
| fvwm-pinboard | `bin/FvwmPrompt/cmd/fvwmpinboard/` | Fixed Form and context menu captions remain pending. User pin labels and paths are data. |
| fvwm-menu-desktop | `bin/FvwmPrompt/cmd/fvwmmenudesktop/`, `internal/xdgmenu/` | Application desktop-entry names use locale-aware external metadata. Generated fixed menu/help labels and diagnostics remain pending. Application-provided text is data. |
| fvwm-menu-directory | `bin/FvwmPrompt/cmd/fvwmmenudirectory/` | Fixed directory menu/help labels and diagnostics remain pending. Filesystem names and user-selected labels are data. |
| fvwm-menu-xlock | `bin/FvwmPrompt/cmd/fvwmmenuxlock/` | Fixed default menu title and CLI help remain pending. Mode names and descriptions from the external locker are data. |
| FvwmPrompt | `bin/FvwmPrompt/FvwmPrompt.go` and supporting packages | User-facing command prompt/help and diagnostics remain pending. Entered commands and results are data. |
| FvwmCommand | `bin/FvwmPrompt/cmd/fvwmcommand/` | Command transport has no separate window. CLI help and errors remain pending. Commands and replies are data. |
| fvwm-clipboard | `bin/FvwmPrompt/cmd/fvwmclipboard/` | CLI help and errors remain pending. Clipboard content is data. |
| fvwm-session | `bin/FvwmPrompt/cmd/fvwmsession/`, `internal/sessionowner/` | CLI help, status and errors remain pending. Provider details and session values are data. |
| fvwm-script-ComExample | `bin/FvwmPrompt/cmd/fvwmscriptcom/` | Communication helper and installed example; fixed output/help needs disposition. Script messages are data. |
| fvwm-desktop-worker | `bin/FvwmPrompt/cmd/fvwmdesktopworker/`, `internal/desktopworker/` | No separate window. Provider observations and errors are data passed to FvwmDesktop, whose fixed presentation strings remain pending. |

## Other installed helpers

`fvwm-root`, `fvwm-perllib`, `fvwm-menu-desktop-config.fpl`,
`fvwm-image-svg-worker`, `fvwm-desktop-capture`,
`fvwm-startup-launch`, `fvwm-native-settings`,
`fvwm-clipboard-capture`, `fvwm-settings-portal`, `fvwm-session-bus`
and `fvwm-file-transfer` are selected in `bin/meson.build`.
They have no independently localized window in this inventory. Their fixed
user-facing CLI help and diagnostics still need disposition. Protocol and
provider values stay data. The settings portal and session bus have explicit
feature-dependent implementations or refusal stubs.

## Existing checks and remaining cases

The [catalog reconciliation](VERIFICATION-2026-11-29-R1-CATALOG-RECONCILIATION.md)
checked all eleven installed catalog lookups for one pager key and source
fallback. The [Slate config check](VERIFICATION-2026-11-29-R1-SLATE-LOCALE.md)
opened English and Georgian Forms and exercised a longer synthetic label.
The [live menu check](VERIFICATION-2026-11-29-R1-LIVE-MENU-LOCALE.md)
checked synthetic translated label insertion, action selection and fallback.
These are the scope and platforms recorded in those reports.

A focused ARM64 Ubuntu/Xvfb Form input run passed the `home` case with
`xft:DejaVu Sans:size=14`. Its receipt records actual cut-buffer insertion
of `é終Q`, cursor navigation, delete and backspace, scrolling, redraw and
neighbor preservation. The fixture compares input values at each step. Its
JSON receipt keeps some expected arrays by reference, so later edits may
change those arrays in the serialized receipt. The recorded actual values
and immediate assertions establish the individual outcomes. The run staged all eleven catalogs. Fontconfig
identified Noto Sans CJK JP for U+7D42 after the guest installed
`fonts-noto-cjk`; this records font availability, not a direct per-glyph
rendering assertion. The owned raw receipt is
`builddir/codex-2026-11-29/r1-locale-surface-coverage/native/form-input/editable/editable-evidence.json`.

For further combined native checks, use `tests/live_x/desktop_live.py` for
default Slate and `tests/live_x/form_transport_live.py` with
`form_input_continuity_live.py` for actual Form input and font behavior.
The latter includes UTF-8 cut-buffer insertion and cursor positions. Use
`tests/live_x/flocale_clip_live.py` for the available Xft/fontset clipping
paths and `tests/live_x/script_text_list_live.py` for Script text/list
behavior. Verify the chosen locale, font backend and installed catalogs in
the run receipt.

Pending representative acceptance includes a longer translated label and
fallback in the actual affected consumer, Georgian and Chinese glyph/font
coverage, Arabic mixed-direction layout, and composed XIM/IME input. Existing
fixtures are candidate drivers for these checks. Their presence alone does
not establish a pass, language review or release-platform qualification.
#54 owns the underlying Unicode, shaping and input contracts. #80 owns
reviewed translations across eleven languages, manuals and comment exports.
