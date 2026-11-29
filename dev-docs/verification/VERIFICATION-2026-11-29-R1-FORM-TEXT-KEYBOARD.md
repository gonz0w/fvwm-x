# R1 Form text and keyboard checkpoint

This checkpoint advances [#54](https://github.com/gonz0w/fvwm-x/issues/54)
and [#57](https://github.com/gonz0w/fvwm-x/issues/57) from PR408's merged
tree `dd2410a15`.

- A native XKB reverse-Tab keysym reaches Form's existing reverse traversal
  when the input method supplies no text bytes. The fixture starts a Compose
  sequence, reverses from the second field to the first, and verifies the
  exact committed values in both fields. It observes ISO Left Tab both
  with and without the Shift modifier.
- Form cursor and paste scanning share the existing bounded UTF-8 scalar
  decoder. Complete characters end at the exclusive paste limit. An
  incomplete or malformed scalar stops the scan, and an empty scan has a
  defined result. Stored input and callback bytes retain their existing
  representation.
- The [keyboard control inventory](../decisions/R1-NATIVE-KEYBOARD-INVENTORY-2026-11-29.md)
  records shipped actions, focus paths, existing evidence and open rows for
  the selected desktop controls.

## Focused verification

The unchanged Form failed the reverse-Tab regression. The next typed
character landed in the second field. The old scalar scanner failed the
new pure test at a cut-buffer boundary inside a character.

| Check | Observed result |
| --- | --- |
| Form input and shared font text policies | Passed, including complete/truncated bounds, malformed scalars, encoded U+FFFD and empty input |
| Local Compose on Xvfb | Nine cases passed, including both ISO Left Tab variants and cancellation on restart, Escape, focus loss and hiding |
| C-locale native input | Passed |
| Editable Form navigation and paste | 16 continuity checks passed |
| Read-only input | Three native cases passed |
| Enlarged Classic browser at 2× on Xorg dummy | Full Details and replacement-window scene passed with the final Form |

The first browser dispatch needed missing build-tree helpers. The first
complete candidate scene hit an intermittent replacement-window placement
assertion. A same-binary retry passed. The first source swap reused the
candidate ELF, so it supplied no baseline comparison. Rebuilding the
changed objects for both versions produced distinct ELF hashes. Both of
those complete browser runs passed. The failing scene is retained, and its
placement cause remains unconfirmed. Final candidate scene SHA-256 is
`55c46132f4cecf1222695a6dee3ea1bed57ca6ab91da94cde89ba9f58b106418`.

Reuse the [local Compose and fallback evidence](VERIFICATION-2026-11-29-R1-LOCALE-CLOSEOUT.md),
[Form input and paste](VERIFICATION-2026-10-27-FORM-POINTER-PASTE.md),
[Buttons keyboard behavior](VERIFICATION-2026-10-22-BUTTONS-KEYBOARD.md)
and the [browser scale and text checks](VERIFICATION-2026-11-29-R1-SCALE-PLATFORM-ACCESSIBILITY.md)
at their recorded scope. The current batch uses one retained Linux ARM64
build. Test logs and binary identities are in
`builddir/codex-2026-11-29/r1-text-accessibility/linux-arm64`.

## Remaining acceptance

#54 still needs the Unicode and shaping comparisons, decisions on shared
grapheme editing and text runs, and real external input-method preedit,
commit and cancellation evidence. The Form cursor in this checkpoint
counts Unicode scalars. The local Compose fixture uses Xlib's local input
method. The Unicode data and fallback behavior of other consumers retain
their documented scope.

#57 still needs the optional AT-SPI profile, semantic state/action export
and assistive-client verification, including service absence and retired
controls. Physical input/display verification stays flagged with #79.
#43 and #80 remain parked.
