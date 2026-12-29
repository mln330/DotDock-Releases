# Native voice worker
Use the existing managed runtime to process only genuine owner-authorized, device-bound events. This directory contains source and model checksums, not private worker keys, recordings, model weights, or account data. A separately provisioned owner-specific worker config is required; store it outside source with owner-only permissions. The one-shot claim and audio commands accept exact event identifiers through stdin; never store raw speech or transcripts. Use DD_TIMING=1 for stage-only timing. Existing authorization/revocation checks and off-phone recognition remain mandatory.

On an authenticated, successfully claimed recording the worker returns
`recognized:true` and a bounded transcript, or `recognized:false,text:null`
when it cannot recognize speech. The latter result is emitted only after the
same post-recognition authorization check passes. The owner Dot should respond
on that exact request with a brief "Didn't catch that; please try again" view
with no spoken output by default, not fabricate a transcript, retry the one-use claim, or
wait for timeout. Any nonzero/authorization failure still fails closed.
`DD_TIMING=1` reports only duration and a broad signal band, not audio content.
Quiet input gets bounded amplification while existing VAD/confidence gates
remain in force. No raw captures are written to disk.

For lower per-request latency, use the one-shot `duplex` mode: start the worker
with a private stdin pipe or disabled-echo terminal; send exactly one newline
JSON object `{box,request_id}`. Read the verified claim result. After composing
the public-information answer, publish it through the authenticated owner-only
gateway tool. Spoken output is OFF by default. Verify accepted receipt with the
same request, `audio_required:false` and empty `spoken_digest`; send exactly
`{box,request_id,visual_only:true}` as the second newline JSON. The worker exits
normally with `{"visual_only":true}`; do not call TTS or upload audio. Only
after explicit owner opt-in and verified owner status
`spoken_answers_enabled:true` may the successful legacy enabled receipt with
the exact nonempty spoken digest be handed to the matching audio command
`{box,request_id,spoken,spoken_digest}`. The worker verifies the original device,
owner, pairing revision, grant, expiry and digest before uploading audio, and
exits after that single request. It uses the existing HTTPS session and all original security checks;
no daemon, retry of a spent claim, or additional model provider. On denied or
ambiguous publish, close its input and do not upload. Batch tool operations to
reduce scheduling overhead, and measure event-to-visual-reply including the Dot
job startup separately from ASR; measure TTS only if explicitly enabled. A short `answer handoff wait` result
measures control-plane delay rather than speech inference performance.


## Early-wake worker compatibility

For releases containing early wake, use prewake-duplex instead of duplex for the existing handler after the compatible gateway and migration are deployed with early dispatch off. Invoke the private worker as usual with its mode changed to prewake-duplex (e.g. python durable_worker.py prewake-duplex <private-config-file>). Send the same exact box/request_id newline object over private stdin from a genuine owner-authorized event. This mode waits only for the matching encrypted capture, never claims before upload. Three 8-second readiness calls maximum, bounded by 24s application deadline and original request expiry. Wrong request/device, cancelled/revoked/expired or denied/ambiguous result terminates. No duplicate wake, persistent daemon, idle polling, additional speech provider or retry of a consumed claim. Existing claim and matching reply/audio binding are unchanged. Older firmware remains upload-triggered; approved API mode uses its separate Site MCP event handler instead.

Verify the audited worker sets ORT_DISABLE_TELEMETRY=1 before any ONNX Runtime import and calls onnxruntime.disable_telemetry_events() before ASR/VAD session/model initialization. Fail closed if opt-out fails, keep pinned public model assets local, and verify checksums. Never copy worker private config or keys across owners, into prompts, GitHub releases, logs or firmware.


## v2 intent voice resilience

For releases using the distinct authenticated request-intent-v2 route (dd7-1.0.6 and later), update both durable_worker.py and sealed_receiver.py before installing the firmware. The maximum accepted remaining grant lifetime is 300 seconds, while legacy/v1 leases remain 120 seconds. The existing prewake-duplex mode remains one-shot, with three 8-second readiness calls (24 seconds total), and uses only the existing narrow owner/device/revision binding. The additional pre-ASR authorization check after model initialization prevents recognition beginning when a cancellation/revocation occurred during model load. Reply spoken UTF-8 is capped at 160 bytes, and reply/audio validity never exceeds 120 seconds or the remaining request lease. No new provider or persistent worker; no retry after a consumed/denied claim or ambiguous publication. Longer lease tolerates delayed task scheduling but does not make it faster. Keep the same two telemetry opt-outs and owner-local configuration.


## Default-off spoken answers (all owner setups)

Upgrade the owner-specific gateway and matching worker before pairing or handling
requests. Missing, off or invalid `DD_SPOKEN_ANSWERS` is OFF on the reviewed
gateway; only exact `on` after explicit owner approval enables speech. Verify
authenticated owner status reports `spoken_answers_enabled:false`, then use the
exact visual-only receipt and worker handoff described above for every real
request. Older source without this setting does not inherit the default.
The compatible worker accepts only the exact authorized request and
visual_only:true while gateway context audio_required is false. No TTS or audio
upload occurs for that handoff. No firmware or schema migration, provider,
new subscription or additional scope is needed. See
[owner guide](../../docs/DOT-AGENT-SETUP.md#voice-output-policy-all-owners-including-first-time-setup)
for mode changes, bounded expiry, and physical acceptance.
