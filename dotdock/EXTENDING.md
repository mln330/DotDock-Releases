# An extensible DotDock

DotDock is a private prototype based on Wisp, not an official OpenAI device or a plug-and-play integration. Production uses generic Dot presentation. NOVA belongs only to the synthetic fixture. No owner/account/site/project identity or actual secret is committed.

Implemented: native configurable display name and avatar accent (`DotDockHome::set_identity`); two native local utilities; native bounded ViewSpec v1 renderer; provider interface v1 with earlier HTTPS adapter; synthetic ask/confirm/wait/private response flow. Generic theme presets and additional avatar packs are extension points, not a completed user theme editor. Identity changes presentation only, never authorization.

## Generative views

Public ViewSpec v1 envelope: `{version:1,view_id,title,nodes}`. Supported nodes: heading/text (text), metric(label,value,unit), progress(label,value,max), chart(label,points), list(items), grid(columns 1 or 2,children), card(title,children), button(label,action:'toggle-details',details:[nodes]). Points are bounded 0..100 values or `{label,value}`. The renderer lays out automatically and scrolls; it contains no material-tracker-specific dashboard implementation. `fixtures/material-planner.json` is replaceable data compiled only into synthetic builds.

No HTML, JavaScript, Lua, links, remote URLs, device commands, external actions or unknown fields. Max 8KiB, 32 nodes, depth 4, 8 children/points, bounded valid UTF-8. Local details buttons only change their own presentation. Invalid specs produce an unavailable view; they do not execute a fallback. Live relay ViewSpec delivery is not wired or approved yet.

AppSpec planned: Dot proposes a new app's purpose, inputs, outputs and explicit allowed host/tool permissions; the user reviews and agrees to install. Wisp's retained local App Studio generates sandboxed Lua, validates it and installs via storage services with an undo/version. Received relay Lua is never executed. The install/permission/rollback UI and end-to-end AppSpec workflow remain unimplemented; existing local App Studio remains available explicitly through Wisp's admin route.

## Own-account setup — planned, not operational

Each person must create and own their private ChatGPT Site and MCP plugin from a reviewed template/recipe. A personal plugin is not assumed shareable. No endpoint, owner ID or token from another instance may be reused. The included example config has no credentials and does not establish a connection.

Proposed wizard: choose a display name/avatar/theme; create the owner-private Site/plugin; open a short-lived local QR or LAN commissioning page after a physical device action; owner authorizes pairing in ChatGPT. Server derives owner from verified platform auth and binds a new opaque pairing generation/handle and purpose-specific revocable credential. Only that device-scoped credential goes into verified native secure storage. No ChatGPT login/session/OAuth token on the device. TLS, physical confirmation, owner approval, short lifetime, rate limits, atomic quotas and unpair/revoke/erase are mandatory release gates. QR contains an expiring challenge, never a credential. Unpair clears local data only after server revocation is confirmed; lost-device revocation happens owner-side.

Current settings show display identity, synthetic response cases and connection details; no pairing QR, credential storage, actual account link or revocation is implemented. `TransportProvider::revoke` explicitly returns Unsupported in the prototype. Final Site gate credential design still needs security signoff; the earlier adapter must not be enabled by simply pasting a Site service credential.

## Site recipe / template requirements

Create a new owner-private Site with MCP enabled; implement owner-authenticated read-request/publish-view tools and separately authenticated device post/poll/ack routes; bind owner and pairing generation in durable storage; publish immutable bounded views by opaque server handle; support atomic revoke/quotas/expiry. Use supported platform owner headers only after ingress validation, never headers supplied by a device as owner proof. No external callback path until platform-approved egress is verified. Owner/account identifiers and credentials are runtime provisioning inputs. This document is a scaffold, not a production server template; obtain the independently reviewed relay version before deployment.

## Roadmap

Security-reviewed pairing/provider lifecycle; owner-specific private Site commissioning; live ask voice pipeline; persistent inbox/cache recovery; complete AppSpec approval/install/rollback; hardware acceptance on ES3C35P; broader bounded ViewSpec layouts and preset themes. No public repository or deployment is created by this track.

Contract compatibility: see [VIEW-CONTRACT.md](VIEW-CONTRACT.md). Finite decimal metrics and recursive detail nodes are supported in the follow-up. Staging and native validators still differ outside the documented conservative shared profile; fixture agreement is not full schema equivalence.
