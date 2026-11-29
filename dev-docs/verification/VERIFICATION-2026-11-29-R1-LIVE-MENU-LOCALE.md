# R1 live Slate menu localization for #45 and #80

The controller now asks the FVWM core to localize fixed labels when it rebuilds
the Launcher, System, Sound, Session and Appearance menus. The same selection
covers discovery status, empty search results and paged application titles.
Application names, search terms, network and battery values, provider detail,
and rows with mixed setting values continue through the existing data-label
path. The menu revision includes which labels are localized, so the retained
menu and popdown recovery agree on how to publish the same English text.

The new native command parses the menu, row kind, message ID and action before
lookup. The result is a single literal display field. Menu control names,
image markers and mnemonic markup have no special meaning in that field.
Disabled rows keep their disabled behavior. The existing AddToMenu command
retains its original semantics. The manual and both installed command
metadata formats document or expose the new command.

## Verification

- Extracted 39 distinct fixed menu IDs. Fourteen were already in the template,
  and the remaining 25 now appear in every catalog with source fallback. All
  eleven catalogs contain all 179 currently extracted IDs. The template still
  includes 65 historical IDs. Default and fuzzy-enabled compilation passed
  for all eleven, and every default compiled catalog matched the previous
  checkpoint byte for byte.
- The focused Go settings, controller and command metadata packages passed.
  Coverage includes the fixed Terminal action alongside an application with the
  same English name, discovery status, existing actions and projection identity.
  The translation extractor rejects runtime data as a message marker. The
  repository checks and deterministic metadata generator passed.
- The retained ARM64 Linux build compiled the affected FVWM core and MFL,
  then installed all eleven NLS catalogs with the Meson `i18n` tag in a
  private destination. Xvfb exercised English fallback and a private UTF-8
  fixture catalog. The translated menu grew from 93 to 173 pixels. A fixed
  Terminal row translated to the literal word `Greyed` and remained actionable.
  Selecting the same-English data row kept its separate action. In both cases
  the actual menu popdown hook ran and an explicitly disabled row stayed inert.

The native fixture exercises the core command transport. The Go tests cover
menu publication separately. This checkpoint reuses prior platform coverage
and does not qualify individual natural-language translations, composed status
messages, manual/comment localization, RTL, input or release installs.
