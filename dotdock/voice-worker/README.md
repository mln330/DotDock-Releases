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
