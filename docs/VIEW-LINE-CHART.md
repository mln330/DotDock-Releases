# ViewSpec line charts (optional v1/v2 extension)

Existing chart nodes remain horizontal bars by default, with 1–8 integer points in the 0–100 range. Explicit `"style":"bar"` is equivalent and does not change rendering. A new opt-in `"style":"line"` presents an unsmoothed native LVGL line series. It supports 2–8 ordered integer points and at most 8 line chart nodes per view (64 chart points total), within the existing view depth, node and byte budgets. A chart may be placed inside a normal card or a two-column grid. It has no device/network actions.

### Contract

```json
{
  "version": 2,
  "view_id": "example-line-chart",
  "title": "Test measurements",
  "nodes": [
    {
      "type": "chart",
      "style": "line",
      "label": "Temperature (C)",
      "min": -40,
      "max": 40,
      "points": [
        {"label":"06:00","value":-20},
        {"label":"12:00","value":8},
        {"label":"18:00","value":18},
        {"label":"23:00","value":-5}
      ]
    }
  ]
}
```

- `style` is optional. Omit it or use `"bar"` for legacy horizontal bars. Any other style is rejected.
- Line charts have a **fixed, visible Y-axis scale**: 0–100 when both bounds are absent. To show signed or other source values, supply **both** integer `min` and `max` within -100,000 to +100,000 inclusive, with `min < max`. Every integer point must lie within that inclusive range. Bounds are line-only and may not be added to legacy bars. No auto-scaling, clamping, smoothing, normalization, invented data, or implicit unit conversions.
- Point label is 1–32 UTF-8 bytes; chart label is 1–64 UTF-8 bytes. Keep labels concise and include the actual unit in the chart label when applicable. All existing text hygiene constraints remain: no URLs, control/format characters, code, markup, or account information. Plain numeric points are allowed; they get 1-based input ordinal labels. Mixed labeled/unlabeled points retain input order.
- X is **equally spaced input order**, not inferred elapsed time or date spacing. Use honest interval labels and choose evenly spaced samples for time series. First/last labels appear under the graph. All exact point labels and values appear in order in the scrollable card. A flat series, endpoints at either bound, and negative or zero data are all valid.
- Arbitrary expressions, additional fields, missing bounds, floating-point values, unknown styles, and out-of-range or too many points are rejected. Producers can continue using metric/text fields for decimals that cannot be represented honestly as integer chart units.
- Relay and current renderer must be upgraded together before the Dot emits the new optional fields; older renderers reject them. Existing bar payloads require no changes.

### Validation and resource boundaries

The native current-renderer and owner-private generic relay use the same chart shape, integer/bounds/point and aggregate-count rules. Source fixtures test both validators, dark/light actual 320×480 LVGL, signed/default/extreme/flat/two/eight-point charts, mixed labels, long labels, grid composition, explicit-vs-default bar pixel identity and 35 malformed rejects. Eight chart nodes × eight values are accepted and nine chart nodes rejected. The offline fixture also alternates 84 actual WASM renders across signed, nested and maximum-chart examples, checks linear-memory growth after warmup, and prohibits network calls.

Run against the exact built module and worker:

```sh
node dotdock/current-renderer/line-chart-fixture.mjs \
  /path/to/dotdock-renderer.mjs \
  browser/unified-lab/generic-worker.mjs \
  /tmp/dotdock-line-chart-test
```

The fixture generates raw 320×480 RGBA frames and a receipt. Native ESP32-S3 non-synthetic scene object compile is an additional build check. Host virtual renderer timing and WebAssembly linear memory are not ESP32 heap, full voice/UI concurrency, audio/transport latency, or hardware performance. Full target link, OTA-slot headroom, physical display and device resource acceptance remain necessary before shipping.

### Combined v23 regression

A clean portable CMake rebuild of the integrated sources passed; actual Activity, long list and detail swipe, report, theme, status-owner isolation, and synthetic transport voice tests remained green. 24 general dashboards in both themes rendered successfully, plus 512 replacements and 15 malformed payload cases. A combined 84-cycle line-specific test had 72 post-warmup presentations, host median 5.4 ms, p95 16.49 ms, max 22.63 ms, unchanged 18,153,472-byte WASM capacity and zero network calls. The [raw receipt](validation-v23/line-chart-receipt.json) is synthetic, not a physical-board benchmark.

### Exact combined ESP32 target link

The v23 native source overlay cross-linked and converted to an ESP32-S3 app using the pinned ESP-IDF configuration and matching dependency libraries. Image 4,133,104 bytes / 4,718,592-byte OTA slot (87.592%); 585,488 bytes remain (12.408%), +2,672 bytes vs v22. Flash text 2,732,580 and rodata 1,283,832 bytes; IRAM 94,159, internal DRAM data 20,916 and bss 25,000 bytes unchanged. App SHA256 0023d78395fd437d9a8a6902bf1e382d24d1ce5341cd35e3a403457ecfff6ea7. Matching source and target-link evidence is in [validation-v23](validation-v23/). This is an incremental pinned target link, not a real run or a production release sign-off.
