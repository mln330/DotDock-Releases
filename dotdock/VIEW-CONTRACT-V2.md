# Local ViewSpec v2 rich primitives (experimental)

This additive schema is implemented in the DotDock native `SceneView` and rendered by the same portable C++/LVGL code used by the ESP32 and browser candidate. Public envelope `{"version":2,"view_id":"sample-…","title":"…","nodes":[…]}` explicitly enables rich primitives. Version 1 retains existing node vocabulary; rich primitives submitted with version 1 are rejected. The normalized internal tree is private to the renderer, not a new wire protocol.

| Node | Exact accepted public keys | Behavior |
|---|---|---|
| `hero` | `type, icon, label, value, detail` | Fixed semantic icon, prominent value, label and provenance/detail lines; no custom styling. |
| `rows` | `type, children` | 1–8 compact `row` children, vertically stacked. |
| `row` | `type, icon, label, primary, secondary` | Icon, compact label, two right-aligned values. Long bounded labels truncate visibly; no action. |

Semantic icon enum: `sun`, `partly`, `cloud`, `rain`, `snow`, `storm`, `fog`, `mixed`, `unknown`, `check`, `clock`, `material`, `queue`, `power`. Each is drawn as local LVGL primitives; there are no image URLs, executable paths, arbitrary SVG, custom code, or new device capabilities. `hero` label/detail are bounded at 64 UTF-8 bytes, value at 24; `row` label 30, primary/secondary 24. Empty values, unknown icons, extra keys, ASCII controls, malformed UTF-8, markup-style brackets, at-signs, URL-like text, javascript/data/file/mailto schemes and selected bidi/format controls are rejected for the new rich text fields. Existing global 8 KiB serialized JSON / 32 internal nodes / depth 4 / 8 children bounds still apply. Older schema behaviors are intentionally unchanged.

Examples: `hero` with `icon:partly`, `value:"36°F"`, `label:"Mostly sunny"`, `detail:"Dec 22 / 3:28 PM PT"`; `row` with `icon:rain`, `label:"Tue 22 Shwr"`, `primary:"H 38°"`, `secondary:"L 34°"`. Same primitives support e.g. workshop material, print queue, clocks, check status. View content scrolls within the existing native safe area's generated-view viewport, leaving navigation available on 320×480 portrait. Font and theme use existing LVGL Montserrat 16/32 and Wisp palette; no platform or board-specific device code added.

## Release limitations

This is an experimental local renderer addition, not permission to submit rich views to a deployed relay. Public relay validation has NOT been upgraded to generic ViewSpec v2, and live device transport/pairing remains disabled. `DotDockHome::show_view` retains its existing compile-time `DOTDOCK_SYNTHETIC_DEMO` gate; the non-synthetic production firmware rejects external view entry. A build of this patch alone therefore does not make a physical ESP32 capable of live Dot integration. A physical demo fixture, if separately authorized and tested, must still display synthetic/not-linked status. No credential or audio paths are changed. Validate original v1 regression, v2 schema corpus, malformed inputs, scroll/navigation, physical-board display geometry and ESP32 resources before release. Browser WASM proof is not physical-device proof. Do not flash or overwrite the preserved fallback merely because this patch compiles.

## Unpaired local preview

The production/unpaired Apps tab can open an explicitly labeled **Explore sample display** control. The in-device handler loads only a fixed workshop ViewSpec v2 literal (title **Offline sample**, fixed sample values and Demo rows). It does not call `show_view`, accept external data, pair the Session, use network or microphone, or trigger remote actions. Home remains **Not linked** and its Dot request is disabled. Print cost and Focus timer remain local. This path tests the rich renderer on physical hardware without pretending to show live printer telemetry or a Dot response. The host-only synthetic demo path is unchanged. Physical board boot/touch/display acceptance remains required.
