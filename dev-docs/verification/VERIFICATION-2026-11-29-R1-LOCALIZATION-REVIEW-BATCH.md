# R1 localization review batch for #80

The [language inventory](VERIFICATION-2026-11-29-R1-LANGUAGE-INVENTORY.md)
and [offline pilot](VERIFICATION-2026-11-29-R1-LOCALIZATION-WORKFLOW.md)
supply the source coverage and tool choices. This batch adds draft wording
and repeatable review commands. A fluent reviewer still needs to approve
each translated entry before release qualification.

## UI drafts

All eleven catalogs have eight new fuzzy entries for the Slate launcher,
panel and menus. Review `Applications`, `Appearance`, `System`, `Session`,
`Files`, `Workspaces`, `Terminal` and `Window overview...` in both the
startup config and the live controller. In context, Workspaces refers to
the window-manager desktops, Session to login/logout controls and Terminal
to opening the terminal application. Preserve the ellipsis on the overview
action. The existing menu IDs, actions and commands stay literal.

All 88 drafts are visible in an explicit fuzzy build and excluded from the
default build. Both modes pass gettext format checks for all eleven languages.
Each default compiled catalog is byte-identical to the accepted #45 catalog,
so the prior native lookup, fallback and layout checks still apply to the
shipped artifacts. Reviewers can check one locale without activating it:

```sh
python3 tools/maintenance/translations.py build --language fr --use-fuzzy \
    --output builddir/review-ui-fr
```

## Manual review inputs

Prepare fresh inputs using the same manual manifest and section extractor
that the existing documentation renderer uses:

```sh
python3 tools/maintenance/manual_localization.py --extract \
    --output builddir/review-manuals
```

Omit `--extract` to prepare sources without po4a. Repeat `--page NAME` to
select a smaller batch. The inventory records source and prepared hashes,
template hashes and the origin of generated includes. Selecting a split
manual also prepares its body. Keep the canonical AsciiDoc sources and
literal examples under their existing ownership.

A disconnected Ubuntu ARM64 container produced 38 source/template pairs
for 34 manuals, including the shared main source and the commands, menus
and styles bodies. The initial attempt failed on FvwmScript's two-line
headings when po4a 0.69 lacked `Unicode::GCString`. It left no partial
output. Installing Ubuntu's `libunicode-linebreak-perl` in the disposable
tool container resolved the dependency. Extraction then ran with no
container network attached. Existing AsciiDoc list-indentation and po4a
wrapper deprecation warnings remain recorded. These are optional
maintainer tools.

The [French FvwmAuto draft](../../po/manual-drafts/fr/FvwmAuto.po) matches
six extracted prose entries. The fuzzy catalog produced English fallback.
A detached review copy rendered the French prose in both man page and HTML
formats with all six literal command blocks preserved. The draft is outside
all normal build and install targets.

## Config-comment review inputs

The manifest selects 28 full-line prose comments in the two shipped
defaults. Each has a stable ID and a hash of its physical source line.
The tools validate the source files and preserve unselected bytes, line
endings and literal command content. A missing entry leaves its English
comment intact. Output always goes to a fresh directory.

```sh
python3 tools/maintenance/config_localization.py extract --language fr \
    --output builddir/review-comments-fr
python3 tools/maintenance/config_localization.py export \
    --catalog po/config-comment-drafts/fr.json \
    --output builddir/review-config-fr
```

The detached [French config draft](../../po/config-comment-drafts/fr.json)
changes only the first three comment lines in the review copy. The remaining
25 selected comments fall back to English. All other lines of the main
config matched byte for byte, and the generated desktop config was identical
to its source. This is a review export. Build and runtime use the original
shipped configurations.

## Release acceptance

Five manual-tool tests and eight comment-tool tests pass. No new runtime
strings are active, so this batch reuses the previous native product
coverage. The remaining #80 work includes fluent review, completion of
manual and comment catalogs, supported-platform package paths and offline
installs, and end-to-end rendering and input checks with reviewed wording
across the required theme configurations.
