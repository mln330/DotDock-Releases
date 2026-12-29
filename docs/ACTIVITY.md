# Activity and completion history

Tap **Active work** on Home to open Activity. In progress groups projects that need owner attention above ongoing work; orange minus and outlined blue circles distinguish these states in either theme. Completed is a separate tab with check marks, never counted as active work. Swipe lists to see more; tap any row to read it. Long details support vertical swipe and explicit Earlier/More controls. Refresh retains reading position and back returns to the prior list position. These read-only views do not resolve a blocker or submit a request; any actual response remains in the user's Dot.

## Data contract

Existing owner-private status snapshot v1 remains accepted without modification. Optionally append a `completed` list of up to eight recent successes, ordered by recency by the publisher. Each record contains only owner-approved `title` (1–64 UTF-8 bytes) and `detail` (1–140 UTF-8 bytes); the other fields and limits of the existing snapshot are unchanged. For example, using wholly synthetic data:

```json
{"version":1,"work":[{"title":"Review fixture","detail":"Owner approval pending","blocked":true}],"reminders":[],"actions":[],"reports":[],"usage":null,"completed":[{"title":"Check mock layout","detail":"Offline render test passed."}]}
```

- Omitted or null completed: history unavailable, displayed as Not synced.
- Empty completed list: synced, no recent completions.
- The feed must contain genuine recent completed **topics or milestones**, not fabricated records or raw Activity internals. Never include private identifiers, secrets, sensitive records, links, or instructions. The relay validates the optional field under the same owner binding, TTL, text restrictions and overall 6800-byte canonical snapshot cap. Completed values are encrypted at rest, not persisted in browser storage, and cleared on expiry, disconnect, or status removal.
- Older v1 clients reject unknown keys. Upgrade relay and renderer together before the publisher sends non-legacy snapshots. Legacy payloads continue to work in the new relay and renderer; old clients should continue receiving legacy payloads until upgraded. No extra model call or polling endpoint is introduced.
- This is a bounded window of recent history, not a complete archive or a source of truth. Actual owner status publication remains explicit; genuine completed topics must be supplied by the existing authorized publisher when deployed.

## Test and build evidence

The v22 Activity overlay builds the same native LVGL home C++ code into WASM and was validated via real 320×480 image frames and simulated touch coordinates. `activity-fixture.mjs` covers active/completed tabs, owner-only status lifecycle, malformed rejection, clear and expiry, row details, light theme, and no outbound requests. `activity-long-fixture.mjs` covers maximum 12 active + 8 completed rows, long titles and details, drag to end, scroll retention/back, and dark/light. `activity-status-fixture.mjs` uses actual SQLite storage and AES-GCM owner scope fixtures; it exercises absent/null/empty/max limits, validation, wrong owner, ciphertext, receipt and clear/expiry.

Build using the exact current-renderer overlay and pinned toolchain, then:
```sh
cd dotdock/current-renderer
node activity-fixture.mjs
node activity-long-fixture.mjs
node detail-fixture.mjs
node status-fixture.mjs
node report-reader-fixture.mjs
node theme-fixture.mjs
```
The two fixture files emit raw RGBA screenshots for review. To run the extended relay test without deploying:
```sh
mkdir -p /tmp/dotdock-synthetic-relay-test
cat browser/unified-lab/generic-worker.mjs browser/unified-lab/status-worker.mjs > /tmp/dotdock-synthetic-relay-test/combined.mjs
cp browser/unified-lab/activity-status-fixture.mjs browser/drizzle/0004_status_snapshots.sql /tmp/dotdock-synthetic-relay-test/
(cd /tmp/dotdock-synthetic-relay-test && node activity-status-fixture.mjs)
```

Native Xtensa ESP32-S3 object compilation without synthetic-demo flag succeeded; home object .text increased from 100,240 to 103,553 bytes (+3,313 bytes). Current renderer WASM increased from 1,825,912 to 1,843,774 bytes (+17,862 bytes). These are build-size measurements, not hardware heap or end-to-end latency claims. Physical target linked firmware, display touch calibration, peripherals, heap watermark, timing and thermal acceptance remain hardware tests.
