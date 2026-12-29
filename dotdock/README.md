# DotDock native appliance track

Start at the [repository quickstart](../README.md). Day 1 notes are preserved in [DAY1.md](DAY1.md) and checkpoint/dotdock-day1; their original UI and no-WASM statements are historical.

The current actual native UI has a friendly assistant avatar, 320x480 portrait clock/date, private cards, one obvious Ask affordance and Home/Apps/Inbox/Setup navigation. Production defaults to Dot and is unpaired. NOVA and workshop examples are synthetic fixture data only. No microphone or actual Dot connection is enabled.

Try Ask → sample listening (microphone off) → physical confirmation → accepted/waiting → private reply → Open. Setup can change display identity and synthetic reply cases. Actual own-account commissioning, secure storage, unpair/revocation and phone approval integration remain planned. Advanced details keeps technical status out of Home.

Local Print cost and Focus timer are implemented native utilities. Material planner is not a hardcoded screen: [ViewSpec data](fixtures/material-planner.json) composes native metric/grid/card/progress/chart/button primitives. The WASM acceptance also loads a novel drill chart without changing C++. `toggle-details` is implemented and preserved when navigating away/back within a view; generic numeric fields, generated calculator formulas and layout-replacement state migration are not implemented. Do not confuse the local built-in cost tool with generic generated app logic.

ViewSpec is bounded, non-executable data. [Extensibility and own-Site setup](EXTENDING.md) describes implemented vs planned features. [Provider v1](../components/wisp_shell/include/wisp/shell/dotdock_provider.hpp) separates transport from presentation. Real relay-generated views remain blocked at the production shell entry pending authorization/security integration. No remote Lua/HTML/JS, links or hardware actions.

Reproduce the UI: `python dotdock/capture_ui.py build/sim/wisp_sim captures`; actual native [WASM harness](wasm/README.md) reuses DotDockHome, Session and SceneView. [Current layout contract](ui-contract-v2.json) is authoritative. Primary control60px (~9.2mm on49mm glass), navigation52px (~8mm); physical acceptance remains pending. Source/renderer dimensions and private-state tests do not prove board display, audio, RAM or Wi-Fi/TLS.

Firmware: activate ESP-IDF6.0.3 and run `bash dotdock/build_firmware.sh` for ES3C35P/ESP32-S3 N16R8. Keep the proven plain-Wisp merged image as fallback. Do not mix image/partition/font sets. No flash has been performed and one board should remain stock until controlled hardware acceptance. Root LICENSE and THIRD_PARTY_NOTICES.md retain upstream attribution.

Regression scope: `ctest --test-dir build/sim` is the unsuppressed upstream suite. The current full run exposed29 obsolete assistant/voice expectations plus the old480px smoke expectation. `python dotdock/test_compatibility.py build/sim` explicitly excludes those30 named cases; it is not a claim of full upstream CI green. Actual test-readiness races are fixed by waiting for the error panel, initial heavy-scene readiness and asynchronous popup disposal, without relaxing measured performance or deletion assertions. Legacy mode-test migration remains before a public release.
