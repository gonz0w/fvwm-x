# R1 offline localization workflow pilot for #80

The #45 source and native-X checkpoint supplies the current UI producer
manifest, catalog baselines and representative text/input results. For #80,
keep source and reviewed PO files in Git. Reviewers may use any offline PO
editor. A hosted Weblate workflow or generated drafts can support review
later. Neither is needed to extract, review, build or use installed content.
A draft stays fuzzy or out of the shipped catalog until a fluent reviewer
checks both wording and immutable tokens in context.

## AsciiDoc pilot

A private Ubuntu ARM64 container used po4a 0.69 and Asciidoctor 2.0.20.
The source for the manual round-trip was the checked-in
`doc/FvwmIconMan.adoc` at `41f44efe1`. Its SHA-256 was
`ef6e034f1a57ff49e9666cfdd81db5d52d5cb674be3e26f0c6abd3d1d81cc5b9`
on both host and guest. One synthetic Spanish paragraph exercised the
following offline steps from a private output directory.

```sh
po4a-updatepo -f asciidoc -m FvwmIconMan.adoc -M UTF-8 -p manual.po
# Copy the catalog to fixture.po and replace one empty prose translation.
po4a-translate -f asciidoc -m FvwmIconMan.adoc -M UTF-8 \
  -p fixture.po -l FvwmIconMan-fixture.adoc -L UTF-8 -k 0
asciidoctor --failure-level WARN -b manpage -o fixture.1 FvwmIconMan-fixture.adoc
asciidoctor --failure-level WARN -b html5 -o fixture.html FvwmIconMan-fixture.adoc
```

Both outputs contained the fixture paragraph. All twelve delimited command
examples matched the source, the table delimiters were preserved, and
`Module FvwmIconMan`, `*FvwmIconMan` and `SendToModule` retained their
spelling. The pilot uses the zero percent threshold only to test a single
paragraph. Publication needs the owning language's reviewed coverage.

The canonical split commands page also rendered with its generated include.
po4a extracted the three stub entries and left the included body outside that
catalog. Extracting the generated body separately produced 1,434 entries.
This makes the include manifest an explicit input for the next manual batch.
A single localized wrapper cannot establish coverage for the commands,
menus or styles text beneath it.

po4a warned about existing unindented list continuations in the IconMan
page. The initial source-only use of the synchronization subcommand failed.
The extraction-specific command succeeded. The installed version deprecates
the split wrapper commands in favor of the unified po4a driver. Use the
runner as optional maintainer tooling while qualifying a complete manifest.
The pilot does not add a Perl requirement to the normal build or runtime.

## Configuration comment pilot

The comment-only fixture selected the opening full-line comment from
`default-config/config` with source ID `default-config.introduction`.
It retained the original file, changed only the selected line in a generated
copy, and compared every non-comment byte including the inline colors in the
`Colorset` directives. The executable stream SHA-256 remained
`5b322bf079a51dd6c76f83a46629b0f54ba7048d7ab6d49f6e462fbcadf6f68c`.
The selected source comment hash was
`1e0859ac015402ae4c13aace7b60f3e66a54c0080fb789c1f563f8d40e8c593a`.

Use explicit comment IDs and matching source hashes in a later complete
export. Export to a new file and keep the original user configuration
outside the workflow. A general exporter still needs to handle continuation
and quoting rules and verify parsed commands. The pilot only replaces a
known full-line comment in the shipped source.

## Acceptance remaining

The fixture paragraph and comment are test data. No new production
translations, localized package paths or hosted integrations ship in this
batch. The eleven language review lanes, complete manual and comment
catalogs, supported-platform man lookup and offline installs, and final
native multi-theme/locale acceptance remain under #80. Reuse #45's selected
locale and input tests for unchanged products while qualifying the
reviewed language and render changes.
