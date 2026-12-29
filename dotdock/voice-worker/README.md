# Native voice worker
Use the existing managed runtime to process only genuine owner-authorized, device-bound events. This directory contains source and model checksums, not private worker keys, recordings, model weights, or account data. A separately provisioned owner-specific worker config is required; store it outside source with owner-only permissions. The one-shot claim and audio commands accept exact event identifiers through stdin; never store raw speech or transcripts. Use DD_TIMING=1 for stage-only timing. Existing authorization/revocation checks and off-phone recognition remain mandatory.

On an authenticated, successfully claimed recording the worker returns
`recognized:true` and a bounded transcript, or `recognized:false,text:null`
when it cannot recognize speech. The latter result is emitted only after the
same post-recognition authorization check passes. The owner Dot should respond
on that exact request with a brief "Didn't catch that; please try again" view
and matching speech, not fabricate a transcript, retry the one-use claim, or
wait for timeout. Any nonzero/authorization failure still fails closed.
`DD_TIMING=1` reports only duration and a broad signal band, not audio content.
Quiet input gets bounded amplification while existing VAD/confidence gates
remain in force. No raw captures are written to disk.

For lower per-request latency, use the one-shot `duplex` mode: start the worker
with a private stdin pipe or disabled-echo terminal; send exactly one newline
JSON object `{box,request_id}`. Read the verified claim result. After composing
the public-information answer, publish it through the authenticated owner-only
gateway tool. Only on an accepted receipt with the same request and exact
spoken digest, send a second newline JSON `{box,request_id,spoken,spoken_digest}`.
The worker verifies the original exact device, owner, pairing revision, grant,
expiry and reply digest before uploading audio, and exits after that single
request. It uses the existing HTTPS session and all original security checks;
no daemon, retry of a spent claim, or additional model provider. On denied or
ambiguous publish, close its input and do not upload. Batch tool operations to
reduce scheduling overhead, and measure the event-to-audio-ready path including
the Dot job startup separately from ASR/TTS. A short `answer handoff wait` result
measures control-plane delay rather than speech inference performance.
