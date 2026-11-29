# Native Form assistive rows and selection

Owner A11Y-01 #57; selected from merged PR416. This extends the optional native
adapter without selecting a toolkit, dependency or shaping engine. The user is
an assistive-client user selecting entries in an existing Form collection.

Each exported list contains its actual rows in native order and exposes the
AT-SPI Selection interface. Selection requests use the same list policy and
watch notifications as keyboard/mouse changes, without activating a command.
Selecting a child adds it and reveals/focuses the row; clearing or deselecting
preserves native focus/anchor/viewport. Mutations are atomic under the existing
native selection limit. Unchanged selections do not emit spurious notifications.

Selection indices have distinct meanings: SelectChild, DeselectChild and
IsChildSelected index all children; GetSelectedChild and DeselectSelectedChild
index the selected subset. See the [GNOME interface contract](https://gnome.pages.gitlab.gnome.org/gtk/atspi2/iface.Selection.html)
and [libatspi wire calls](https://gnome.pages.gitlab.gnome.org/at-spi2-core/coverage/atspi/atspi-selection.c.html).
No text-selection meaning is inferred from collection selection.

Rows belong to a published snapshot. Their object IDs are never reused for a
different lifetime: generation/count replacement retires the prior range,
whereas same-generation selection, focus, scrolling and scale preserve it.
Callbacks revalidate current ownership and hidden state. Queued operations must
observe the preceding native mutation, including selected-subset indexing.
Neither the bus worker nor copied snapshots own Item pointers or issue X calls.

The existing 256-object cap includes all rows, not only the visible viewport.
No partial tree is advertised as a complete native collection. Overflow,
identity exhaustion or invalid metadata retires optional export with a diagnostic;
ordinary native input remains available. This is a finite component, not full
large-collection accessibility or complete #57 acceptance. No cap is raised.

Actual-client/native-state observations, source identities and support limits
belong in the owning verification report. Full keyboard/control inventory,
other modules, theme/support and physical acceptance remain under their owners.
#54 retains its Unicode/shaping adoption boundary; #43/#80 remain parked.

The [viewport/scale/capacity and disabled-profile checkpoint](../verification/VERIFICATION-2026-11-29-FORM-ASSISTIVE-BOUNDARIES.md)
adds actual-client evidence for these bounded contracts; broader #57 acceptance
and collections exceeding the existing export bound remain open.
