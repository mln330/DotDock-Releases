# Protected physical DotDock gateway
Generic source of the verified HTTPS native-device gateway. Deploy a private owner-bound copy using the Sites hosting workflow. The address may be Internet-reachable only when application-layer owner and device authentication are enforced. The service is locked until independently provisioned exact owner binding, protected hardware, and separately approved data scopes. No commissioning fixtures or raw browser dashboard are permitted on the real gateway. No secrets, owner identifiers, live device bindings, or Site project metadata are tracked here. Build `mkdir -p dist/server && python source/bundle.py` after creating the authorized Site manifest; use migrations in order.

### Owner-scoped status configuration

The published generic source does not contain a real owner's project names.
The existing protected owner/box/revision binding and independent hardware
attestation remain mandatory. In the server-side deployment configuration,
set `DD_WORK_PROJECTS_JSON` to a JSON array of one or two expressly
owner-approved project-name prefixes, e.g. `["DotDock","ExampleProject"]`.
Never accept project configuration from a client request or a device header.
Names match exactly or at a space-delimited title prefix. The canonical sorted
list is SHA-256 bound to the consent receipt digest at grant time; changing
the list under the previous receipt causes read/publish/restore to fail.
A new owner-approved receipt and new grant are required for a changed policy.
Omitting or malforming the setting disables the work/dashboard authorization.
Dashboard publication also requires its separate consent and live work grant.
The generic native client may render bounded titles only from its existing
authenticated encrypted gateway; the gateway remains the authority deciding
which owner records are within scope. Scope and schema permit only 3 active
work rows, 1 completed row, and 1 report; no account actions are added.

These are isolated synthetic fixture-tested source interfaces, not a
deployment or permission to read any person's account.

### Optional API-credit speech

The external speech worker remains the default. See [OpenAI speech provider](OPENAI-SPEECH.md) for the explicitly enabled Site-only ASR/TTS option, account/billing authorization, event-handler change, current runtime constraints, and validation/rollback checklist. No API calls occur in the default mode.


### Optional early voice wake

Releases containing migration 0020_voice_prewake.sql add a device-signed intent route to the same gateway. Set DD_PREWAKE_ENABLED=1 only after the compatible gateway and updated private worker/event handler are ready for the verified owner and device. The event schema remains opaque box/request_id; never duplicate callbacks or create a second subscription. With the flag off or separately approved API speech selected, the compatible intent route defers the event until encrypted upload. Older devices use their legacy route. No new owner data scope, additional Site, provider or persistent listener is added. See [owner setup and release order](../../docs/DOT-AGENT-SETUP.md).


### Versioned voice intent lease (dd7-1.0.6 and later)

The additional device-authenticated `/durable/device/voice/request-intent-v2` route uses its own intent/v2 HMAC domain and a bounded 300-second request lease. Existing legacy and v1 routes remain 120 seconds. No new D1 migration beyond 0020 is needed. Keep the same owner's Site, grant, device revision and one subscription. Update its worker and verify the compatible routes before firmware installation; early disabled/API speech retains upload-triggered behavior. Reply envelopes/audio retain a maximum 120-second lifetime capped by request expiry. Accepted authenticated cancel revokes and scrubs retained encrypted capture/reply; expired capture is scrubbed on subsequent authenticated gateway activity (including normal device cleanup or existing owner refresh), and database-time expiry prevents subsequent claim even without traffic. Zero-traffic physical deletion at an exact millisecond is not guaranteed by Sites/D1. No new recurring model task or listener. This improves tolerance of scheduling delay, not guaranteed latency.


### Independent view acknowledgement and audio (dd8-1.0.7 and later)

Update this same gateway before installing the signed firmware. The authenticated `/durable/device/voice/audio-playback-v2` route separates audio state from the display result and requires acknowledgement of the exact view before one-use audio consumption. Signed waiting receipts bind the exact request, owner/device/revision, original reply expiry and a fresh nonce; denial, ambiguous consumption or terminal unavailable does not authorize retry. Audio waiting is bounded to 30 seconds from receipt of the answer and never crosses the existing reply expiry. Older firmware retains the original native playback route. No D1 schema migration, speech worker or event handler change, new Site or data grant is introduced. The public-information marker continues to originate only from the gateway. The actual displayed view, explicit saved snapshot and physical audio must be verified separately.
