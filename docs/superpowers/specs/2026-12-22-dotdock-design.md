# DotDock Day 1 design

Authorized by The project owner on 2026-12-22: develop two separate tracks and use emulation before boards arrive. This local branch supersedes upstream assistant-first behavior only in DotDock. Apache-2.0 and third-party notices remain intact. No publish, push, flash or paid API calls.

Dot owns personal context. Wisp retains board, recovery, local scenes, admin and voice layers. Native home shows actual relay state, private cards hidden until physical reveal. Device confirmation precedes each bounded today_brief request. Queued means accepted, never fabricated processing. Only typed text/status/metric cards are supported, never Lua or device commands. Approval stays on the phone. Voice routes fail closed until a paired Dot transport exists; no silent local assistant fallback.

Protocol: POST /api/device/requests; GET /api/device/inbox?after=opaque; POST /api/device/ack. Request version 1, request_id, today_brief, text, UTC created_at, owner_confirmed. Credentials belong in native secure storage: Site service token and separate per-device bearer. This first firmware does not provision credentials or claim real pairing. The synthetic simulator has no network side effects. Pairing, TLS and real account integration are release gates, not simulated proof.

Timeout 60s, physical confirmation 60s, minimum request interval 10s, private reveal 30s, batch <=8, inbox <=16KiB, TTL <=24h. No prompt persistence. Session reboot resets unpaired and empty (privacy safe); durable pairing/cache recovery remains a release gate. UTC clock must be set.
