# Shared text and optional assistive checkpoint

Owners: TEXT-01 #54 and A11Y-01 #57. Base: merged PR409 `ac0ce66de`.
The owner selected grapheme, shaping, IME and assistive work together, with
accepted evidence reused and physical input/display checks still flagged.

## Ready integration

The optional `session-dbus` profile gives native Form a bounded AT-SPI adapter.
A one-shot transport worker discovers an already enabled accessibility launcher
and opens private bus connections. It reads no Form or X state. The ordinary
module thread owns snapshots, semantic queries and all actions. No optional
service is started when the launcher is absent or disabled. A stalled startup
can be abandoned without joining its thread or delaying Form teardown.

Startup-owned controls have stable, nonreused IDs. Text, labels, buttons,
choices and list containers expose their supported names, roles, states and
pixel bounds. Input text uses AT-SPI Unicode character offsets, independently
of display pixels. Actions resolve a current control and use Form's existing
focus, choice and command paths. Withdrawal revokes action authority before
queued calls can execute again. Missing services preserve ordinary keyboard
operation. This profile has no mandatory toolkit or assistive package.

The adapter admits at most 256 nodes, 1024-byte names and 4096-byte text values.
Long or invalid field values omit the Text interface; invalid tree metadata
retires export with a diagnostic. It does not export dynamic collection rows,
Selection, editable text replacement, word/sentence geometry or a bulk Cache.
Clients may report the unsupported Cache interface and query Accessible objects
directly. These limits leave broader #57 acceptance open.

## Grapheme and shaping comparison

`tests/text_eval` freezes 18 common cases and isolates the project scalar
helper, existing Go x/text width use, utf8proc, libgrapheme, a scalar Xft/FriBidi
model, direct HarfBuzz, PangoXft and PangoCairo. It preserves original bytes.
Five alternating process samples per backend record supported boundaries,
normalization, layout, CPU/wall time, loaded objects, font selection, missing
glyphs and process peak RSS. Work differs by backend; these are not equivalent
editable-widget speed rankings. Layout prototypes do not draw or handle IME.

**Disposition: defer production adoption of both Unicode and shaping candidates.**
The Linux ARM64 measurements establish feasibility and useful correctness
observations. Five support profiles, complete dependency/install costs and an
integrated measured-run/edit workload remain unqualified. This checkpoint
neither selects a mandatory dependency nor replaces the existing text engine.
The comparison harness and measured observations are reusable inputs for #54.

## IME stop and continuation boundary

Local signed WIP `59f4138b1` on `codex/r1-text-shaping-atspi` retains bounded preedit
policy, callback/style experiments, a drawing adapter and external-provider
fixtures. Pure policy, local Compose and ordinary editing passed. Fcitx root
style first exposed reset-before-Return discarding composition. After changing
key ownership, both root and callback profiles stopped completing the observe
action. Deferred callback drawing did not establish a passing correction.
The bounded investigation stops; original failures and the source-instrumented
trace remain retained. The exact cause of the later stall is unresolved.

Do not merge or activate those IME experiments, restart their trials, or claim
external IME support from local Compose. A subsequent finite plan must first
isolate protocol forwarding/reset ordering with an independent observer and an
unchanged baseline. The ready adapter is built from PR409's unchanged IME path.

Both issues remain open. Selected control inventory, broader keyboard/focus,
collection semantics, full support and theme/input acceptance retain their
owners. #79 keeps physical input/display, #222 physical docking. #43 and #80
remain parked; only the feature's own Form setup/help changes here.

## Additional whole-frame diagnostic

A later probe demanded continued process survival after mapping and destroying
Form's entire frame under a server grab. Both adapter variants and unchanged
PR409 aborted; the exact failing X request remains unestablished. That exceeds
stale-action refusal and is retained as an explicitly failing diagnostic,
not a component pass. General frame retirement is not repaired by this batch.
The new coordinate query guards only its own expected BadWindow by serial
and frame ID, forwarding unrelated errors to the existing module policy.
