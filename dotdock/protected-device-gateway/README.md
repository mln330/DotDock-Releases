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
