# Module UI scale metadata handoff — 2026-10-27

Owner: Cam. This is the initial foundation checkpoint for
[MODULE-SCALE-01 #51](https://github.com/gonz0w/fvwm-x/issues/51), coordinated
with [FILE-VIEW-01 #69](https://github.com/gonz0w/fvwm-x/issues/69). The
[release contracts](RELEASE-CONTRACTS-2026-10-26.json) and
[tracker](../PROJECT-TRACKER.md) retain their full acceptance and status.

## Accepted checkpoint and boundary

The lead accepted an additive, core-owned, versioned `M_CONFIG_INFO` monitor UI
snapshot carrying the committed topology epoch, effective quarter-scale factor,
monitor identity and actual-pixel geometry. A strict bounded consumer library
must publish complete snapshots atomically; an actual native module probe is part
of this checkpoint's acceptance. Existing `Monitor` records and configuration
remain unchanged. Native packet types and installed Perl wire metadata do not
change. No new resident process, dependency or live `MonitorScale` reload is
included.

The foundation introduced the metadata boundary. Subsequent Form and browser
work adopted it for FVWM-owned UI. Client, X11 and module geometry remains in
actual pixels. The existing core owns scale and topology.

## Snapshot contract

The frozen [consumer header](../../libs/module_ui_scale.h) specifies these text
records inside the existing `M_CONFIG_INFO` channel:

```text
MonitorUI 1 BEGIN EPOCH COUNT ROOT_FALLBACK
MonitorUI 1 ROW EPOCH INDEX ATOM QUARTERS PRIMARY X Y WIDTH HEIGHT NAME_HEX
MonitorUI 1 END EPOCH COUNT
```

The epoch identifies the committed topology; scale configuration is initial-only,
and effective factors are recomputed for committed RandR topology changes. The
epoch is exactly 16 lowercase hexadecimal digits and nonzero. Count is
1–64; row indices are sequential and zero-based. The atom is nonzero and
32-bit, quarters are 4–16, and boolean fields are 0 or 1. Rectangles use
checked actual root pixels. Names contain 1–256 non-NUL bytes encoded in hex;
the emitter uses lowercase and the parser accepts either case. Numeric fields
other than the epoch and name encoding are strict decimals. Work areas remain
in the existing record.

The API owns snapshot, receiver and formatted bundle state. Validation and
formatting reject invalid data; a failed format supplies no partial bundle.
A zero-initialized receiver stages rows and publishes only a complete end record.
Its statuses distinguish ignored, staged, published, unchanged and refused
records. Exact same-epoch replay is unchanged; conflicting replay is refused.
Refusal, loss or abort preserves the last good publication. If the core cannot
prepare a valid complete bundle, it emits no partial `MonitorUI` snapshot and
continues the existing `Monitor` records. Selection returns a
borrowed row and reuses existing monitor ownership and hysteresis. [Focused Linux results](../verification/VERIFICATION-2026-10-27-MODULE-UI-SCALE.md)
qualify this foundation. The installed consumer outcomes are linked below.

## Existing shipped consumer inventory

The [Meson module list](../../meson.build) and its optional notification
target define the installed set. The table records the scale owner and
geometry boundary for each shipped native consumer. Runtime qualification for
each entry is limited to its linked evidence.

The core's existing [`Monitor` producer](../../fvwm/module_interface.c) emits a
name followed by 14 integers in this order: flags, page counts x/y, viewport x/y,
viewport maxima x/y, current desk, combined screen width/height, and work-area
insets left/right/top/bottom. The existing record has no effective UI scale.
Page counts and desk/flags are not pixel values; viewport, extents and insets
represent actual geometry. The record and its consumers remain unchanged here.

| Shipped consumer | Input and geometry boundary | R1 behavior and evidence |
| --- | --- | --- |
| [FvwmForm](../../modules/FvwmForm/form_scale.c) and [file browser](../../doc/fvwm-file-browser.adoc) | MonitorUI epoch, atom, quarters, primary and actual root rectangle select the Form UI scale; legacy Monitor work-area insets constrain startup. | Opt-in viewport layout scales Form-owned text and controls. The browser delegates to Form. [Viewport and browser results](../verification/VERIFICATION-2026-10-27-VIEWPORT-SCALE.md) and [four-factor retest](../verification/VERIFICATION-2026-11-29-R1-BROWSER-SCALE-LAYOUT.md). |
| [FvwmPinboard](../../modules/FvwmPinboard/pinboard.c) | MonitorUI identifies the output and supplies its actual root rectangle and quarters. Desk/page inputs remain independent. | Pinboard scales its own cell dimensions, icon size and fonts. [Installed pinboard acceptance](../verification/VERIFICATION-2026-10-28-PINBOARD-ACCEPTANCE.md). |
| [FvwmTray](../../modules/FvwmTray/tray.c) | MonitorUI monitor rectangle and quarters inform tray-owned UI. Native selection and embedded clients retain their X geometry. | Tray uses its anchor monitor for its bar and SNI rendering. [Mixed-output tray evidence](../verification/VERIFICATION-2026-10-30-TRAY-BAR.md). |
| [FvwmNotify](../../modules/FvwmNotify/notify.c) | Optional build target. MonitorUI provides scale and output geometry. Legacy Monitor insets constrain notification placement. | Notification-owned windows, text and action targets use the monitor scale. [Installed and nested-X acceptance](../verification/VERIFICATION-2026-10-30-NOTIFICATION-ACCEPTANCE.md). |
| [FvwmPager](../../modules/FvwmPager/messages.c) | Parses all 14 legacy Monitor values and projects actual-pixel client geometry. | Its configured `DesktopScale` remains a projection divisor. [Pager monitor tests](../verification/VERIFICATION-2026-10-08-PAGER-MONITOR.md). |
| [FvwmRearrange](../../modules/FvwmRearrange/FvwmRearrange.c) | Legacy Monitor fields and work-area insets determine the actual-pixel placement box. | Placement stays in actual pixels. [Native monitor and work-area tests](../verification/VERIFICATION-2026-10-08-MODULE-MONITOR.md). |
| [FvwmIconMan](../../modules/FvwmIconMan/fvwm.c), [FvwmIdent](../../modules/FvwmIdent/FvwmIdent.c) | ConfigWin monitor ID and frame geometry describe managed windows in actual pixels. | Keep configured IconMan and Ident rendering and native packet geometry. |
| [FvwmMFL](../../modules/FvwmMFL/request.c) | The desktop monitor query declares viewport, page and work-area units as actual pixels and uses indices for desks and pages. | Preserve query units when UI scale changes. |
| [FvwmButtons](../../modules/FvwmButtons/FvwmButtons.c), [FvwmScript](../../modules/FvwmScript/FvwmScript.c) | Configured layout and native X geometry; no MonitorUI reader. | Existing configured fonts and sizes control their own layout. Swallowed windows retain their client geometry contract. |
| [FvwmAnimate](../../modules/FvwmAnimate/FvwmAnimate.c) | Icon and frame packet rectangles are actual pixels. | Preserve coordinates in animations. |
| [FvwmAuto](../../modules/FvwmAuto/FvwmAuto.c), [FvwmEvent](../../modules/FvwmEvent/FvwmEvent.c), [FvwmBacker](../../modules/FvwmBacker/FvwmBacker.c) | Event/command consumers. Event recognizes monitor events; Backer uses desk/page state. | Preserve event interpretation. Backer maintenance remains with #258. |
| [FvwmPerl](../../modules/FvwmPerl/FvwmPerl.in) and [perllib](../../perllib/meson.build) | Installed command and event metadata. MonitorUI is text inside the existing M_CONFIG_INFO payload. | Preserve installed metadata, packet types and layout until Perl retirement. |

## Verification and remaining work

The [module snapshot checkpoint](../verification/VERIFICATION-2026-10-27-MODULE-UI-SCALE.md)
covers checked publication, real monitor movement and removal, replay and
restart. [Current results](../verification/VERIFICATION-2026-11-29-R1-SCALE-PLATFORM-ACCESSIBILITY.md)
cover the runtime config-read boundary. [Form and browser support](../verification/VERIFICATION-2026-11-29-R1-NATIVE-BROWSER-PLATFORMS.md)
and [native module support](../verification/VERIFICATION-2026-11-29-R1-NATIVE-MODULE-SUPPORT.md)
record the affected platform checks.
`MonitorScale` and `MonitorScaleFallback` apply at startup. Re-reading those
commands in a running core leaves the committed scale policy intact; live
RandR changes still update the committed topology. The
[manual](../../doc/fvwm3_manpage_source.adoc) describes precedence and the
safe 1× fallback. Keep physical output/input and any remaining affected
support-profile evidence explicit.
