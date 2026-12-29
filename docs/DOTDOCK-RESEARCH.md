# Prior art and practical next improvements

Research pass: 23 December 2026. Primary project documentation is linked below; features are project claims unless validated in this repository. No third-party code was copied or executed for this review.

| Project | Relevant approach | DotDock takeaway |
|---|---|---|
| [Wisp](https://github.com/ethansunqing/Wisp) | Native shell, streamed voice, independently bounded Lua scenes, LAN administration, reminders and explicit scene rollbacks | Retain durable native navigation and local tools. Use an owner-reviewable "pin a view" workflow; keep arbitrary code out of remote ViewSpec. |
| [usedhonda/dots-device](https://github.com/usedhonda/dots-device) | Secure tunnel polling, assistant events, animated character, choice/receipt flow and hardware acceptance | Persist an answer with stable ID and revision; send once, show Pending until the matched authenticated acknowledgment arrives. Study only if the supported tunnel/events capability is available to this owner. |
| [rsms/esp32-dot](https://github.com/rsms/esp32-dot) | Low-light sleeping character, paginated attention messages, confirmed choices, USB pixel capture and simulated touch, redraw benchmarks | Add native attention state and a usable read/answer UX. Implement a debug-only USB screenshot and touch-replay harness for trustworthy hardware regression. Their device is different, and its bridge depends on a host, so it is not plug-compatible. |
| [uezo/dots-bridge](https://github.com/uezo/dots-bridge) | Decouples outbound events from async replies and push callbacks; explicitly requires MCP Events | Use a queue/receipt split and immutable rendering payloads; no unbounded background model polling. Capability must be verified, not assumed from another developer's project. |
| [XiaoZhi](https://github.com/78/xiaozhi-esp32) and its [LCDWiki board port](https://github.com/78/xiaozhi-esp32/tree/main/main/boards/lcdwiki-es3c35p) | Audited board-specific display/touch startup, audio codec and network transport, compressed audio | Test the ES8311 capture-to-playback transition against the known board code; maintain narrow device capabilities, not automatic general MCP execution. |
| [Home Assistant Voice Preview Edition](https://www.home-assistant.io/voice-pe), [ESPHome Voice Assistant](https://esphome.io/components/voice_assistant/), [microWakeWord](https://esphome.io/components/micro_wake_word/) | Explicit voice state and privacy, local keyword option, voice-activity detection and memory tradeoffs | Push-to-talk first. Optional local wake word only with user opt-in, test accents/background noise, CPU/RAM profiling and clearly visible listening state. No continuous upstream capture. |
| [LVGL display documentation](https://docs.lvgl.io/) and [ESP-IDF memory allocation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/mem_alloc.html), [RAM usage](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/performance/ram-usage.html) | Native widgets, overlapped rendering, regional allocation measurements and stack high-water marks | Keep a bounded view tree and incremental redraw. Measure actual DMA-capable heap and largest block under load, not just free PSRAM or WASM browser memory. |

## Proposed priorities, not shipped claims

| Priority | Improvement | Expected gain | Gate |
|---|---|---|---|
| P0 | Standalone Activity page with Active / Needs you / Completed, list touch navigation and clear status indicators | Home remains small; task history becomes usable | Backward-compatible bounded status schema, real owner data only; expiry and empty state tests |
| P0 | Hardware-faithful debug screenshot, touch replay and heap/timing samples | Prove browser parity and catch display/peripheral regressions | Debug-only local path; no private screen capture or touch control exposed remotely |
| P0 | Event-driven status dedupe by normalized payload hash and state revision | Eliminates unnecessary model requests | No wake while unchanged, expiry honest, changes published only through verified supported owner connection |
| P0 | Safe pairing, device credential and reboot/revocation lifecycle | Reproducible for separate owners | Fail closed by default; no account tokens, independent owner-isolation and expiry tests |
| P1 | Pinned generated views, safe local refresh and source/as-of labels | Personal dashboards beyond one-off requests | No arbitrary code, bounded persisted data; refresh only when data is available without extra model calls, otherwise explicit user action |
| P1 | Bounded resolution picker in Needs you / Action item detail | Resolve simple blockers at the device | Idempotent, revisioned, expiring, owner-bound choice; show sent vs acknowledged truthfully |
| P1 | Generic comparison cards, compact line/bar charts, accessible empty and error states | ESPN-style scores, energy, workshop, calendar and financial examples without domain code | Varied unseen fixtures, dark/light contrast, long/negative/missing labels and exact view bounds |
| P2 | Sleeping avatar, dim idle screen and scheduled quiet hours | Pleasant desktop companion; lower distraction | Wake latency, animation frame budget, no flashing/errors while asleep |
| P2 | Opt-in local wake keyword | Hands-free mode | False-trigger testing, recording indication and explicit opt-in, RAM/CPU under simultaneous display/audio; no promise until measured |

### Design rules

Build primitives that improve all views (spacing, smart truncation, native wrap, neutral chart axis labels, accessible numbers and stable navigation). Avoid adding weather-specific or sports-specific code to make one demo attractive. The assistant selects declarative content; the renderer determines how it fits a 320 × 480 display. Show provenance, unit and as-of labels when meaningful. Keep decorative artwork sparse to preserve readable space. Prefer a fast local fallback or a truthful "Unavailable" over a fake answer.

For the proposed hardware benchmark, see [testing guide](DOTDOCK-TESTING.md). Keep a record of whether each feature was source-reviewed, compiled, simulator-tested, target-linked, physically demonstrated, or validated against the real owner connection. None of the cited prior art is a basis for bypassing an unavailable platform feature.
