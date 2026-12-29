# Optional idle feed: isolated candidate, disabled by default

Base: exact final DD8 visual-only gateway source (default spoken answers off).
No deployment, live consent, actual owner data, source instrumentation or
additional event/provider/model wake is part of this patch. Existing v1 status,
voice, dashboard, pairing/unlink routes and grants are unchanged.

## Scope and provisioning

Apply additive 0021_idle_cards.sql only after review to an owner gateway
requiring the new optional scope. The existing authenticated owner MCP and
hardware attestation remain prerequisites. Feature flag alone does not grant.
Host evidence must come from a separately authorized current genuine consent,
not the model, arbitrary client request or reused dashboard/hardware digest:

- `DD_IDLE_FEED_ENABLED=1` optional master switch; absent/off denies read,
  publish and grant. No new owner automatically opts in.
- `DD_IDLE_ACTION_CONSENT_DIGEST`: distinct exact 64-hex host receipt for
  independently approved action/recorded work numeric aggregates, never raw task or activity fields.
- `DD_IDLE_PUBLIC_CONSENT_DIGEST`: independent distinct exact 64-hex host
  receipt for verified public-interest headline/idea only.
- `DD_IDLE_PUBLIC_TOPICS`: owner-selected neutral categories in canonical
  order (subset of technology,making,science,outdoors,books,sports,general).
  No default, no inferred private category. Change selection through reviewed
  revoke/regrant; changing host receipt/config silently denies old grant.

Once actual owner approval and protected hardware are independently verified,
owner explicitly calls `enable_protected_idle_category` with exact box and
one category, either action-daily-aggregates or public-interest-glance. The
persistent grant is bound to the same owner/device/revision and current consent
and hardware. Both categories remain individually separate, rotate the combined
fresh grant ID on change, and delete prior ciphertext; re-publish only still
approved categories. `revoke_protected_idle_category` works for exact owner
even if host consent was withdrawn. A withdrawal or mismatched attestation
denies read/write immediately at gateway; a device already offline cannot
receive instant revocation, and local bounded expiry is still mandatory.
Unlink triggers delete and erase grant receipts in same DB transaction.

## Publishing and source truthfulness

Use the existing approved owner publisher cadence only after the new scope
is approved. Tool `publish_protected_idle_cards` exact args:
`{"box":"<paired box>","cards":{"version":1,"cards":[...]}}`.
No private action IDs, titles, notes, customer names, raw source URLs,
account details, arbitrary renderer scenes, or click actions. The gateway
validates source-shaped counts and timestamps but cannot independently
establish real provenance. Publisher MUST verify complete authoritative
lifecycle coverage before reporting opened or done event totals; unknown
days are paired null, never inferred zeros from a current task list. Current
open listed counts remain existing local metrics and must not masquerade as
historical completed item counts. No authoritative action lifecycle history source has been verified; do not
populate the action-lifecycle trend unless independently validated. Separate
`trend.metric:'recorded-work-completions'` counts distinct currently retained
complete Activity items in explicitly selected approved project topics by exact
completed_at after full authoritative list traversal. It is a retained-item
observation, not all action closures, all productivity, or immutable historical
event coverage. Each bucket has opened:null; closed is null if the source
traversal is incomplete, otherwise a count (zero means none currently recorded).
Separate `kind:'metric',metric:'open-user-actions',value:0..9999` is allowed only
from the complete authorized current private action-item snapshot; this is
current open actions, not historical open counts, not capped listed rows.
Display exact distinct labels and independent age; do not substitute one for
another. The generic source patch contains no selected project names or live
data, and consent receipt must cover these specific aggregate types before use. Public headline sources must be verified and cited
in an appropriate normal owner brief, not linked/executed on idle; use selected
neutral topics only. Label suggestions Idea, never actual completed work.
Empty exact cards array is legitimate clear.

Payload <=4096 UTF-8 bytes, max six cards; at most one trend per metric (action-lifecycle and recorded-work-completions), one open-user-actions metric, <=2 headlines, <=2 ideas. Random 16-hex card ID; count 0..9999
or paired null for action-lifecycle; recorded-work-completions has opened:null and closed count/null. Seven actual local calendar-midnight intervals, 23/24/25h,
consecutive date and UTC boundaries, observed time in final day. TZ UTC/PT or
supported IANA path label <=48 ASCII; gateway validates true local midnight
via Intl. Trend and current-open metric source lifetime <=2h; headline <=12h from observation and
<=24h from actual publication, publication not future and <=24h old; idea
<=24h. Card observation <= envelope issuance, card expiry > issuance. Strict
exact keys, text caps, no controls/bidi/URLs/key-like content. Previous
same headline/idea within current encrypted snapshot cannot extend source
observation/expiry; trends cannot roll observation backwards. Source publisher
must deduplicate across removed snapshots too; gateway retains no public
or private historical content. Never fabricate source refresh times.

## Device wire

POST /durable/device/idle/read, no browser Origin/Sec-Fetch-Site headers,
JSON exact `{box,ts,nonce,last,proof}`; fresh 32 hex nonce, ts +/-30s,
last is existing global committed sequence floor. Proof HMAC SHA-256 reader
key over LF-joined `dotdock/idle/read/v1,origin,owner,box,ts,nonce,last`.
Only exact active device grant can consume nonce. 200 JSON `{wire,proof}`;
wire string is canonical serialized array:
`["dotdock/idle/v1",origin,owner,box,revision,grant_id,seq,issued_ms,expires_ms,ivhex,cipherhex,taghex]`
<=9000 bytes. AES-256-GCM uses HKDF-SHA256 from status key, empty salt,
UTF8 info dotdock/idle/v1; metadata first9 exact JSON array bytes as AAD,
fresh 12-byte IV and 16-byte tag. Response proof HMAC reader over LF-joined
`dotdock/idle/read-receipt/v1,origin,owner,box,nonce,seq,sha256(wire)`.
Header/body no-store; 404 empty or 403 denied must clear on-device extension
cache (network loss only retains content until unchanged absolute expiry).
Validate exact receipt and paired identity, AES-GCM, source times/schema,
trusted time, commit shared sequence BEFORE display. Server revision/grant
are authenticated metadata; device must not claim its existing sealed Link
stores those values. Replay/nonce/expired/revoked/wrong revision denied.
Restore only under authenticated fresh nonce when stored seq <= floor, shared
sequence CAS compares original encrypted snapshot and actual global sequence;
original issue, expiry and exact card source times unchanged. Envelope
expires <=issued+2h and <=latest card expiry; individual expiry still applies.
No model wake or dynamic host. Device should not query per frame; bound read
cadence to 10 minutes, skip when feature/category disabled, use existing RAM
cache and no persisted plaintext. Source schema independent from exact v1.

Server enforces expiry at actual SQL time; physical deletion occurs at
the next authorized idle read/publish, category revoke or unlink. No strict
physical deletion guarantee when owner/device inactive and zero traffic.
Existing global sequence contention returns deny/clear, no tight retries;
another publication may win, and the next bounded sync obtains a fresh read.

## Verification and limitations

Actual local in-memory SQLite gateway entry/MCP fixture uses synthetic pairing,
independent test attestation/consent, exact cryptographic wire and nonce receipt,
wrong owner/origin, old v1 compatibility, rollback/CAS races, per-category
revoke and unlink erasure, source null vs verified zero, DST spring/fall,
invalid text/count/key/date/timestamps, stale metadata and expiry. No true
owner counts, headlines, consent, production migration, physical acceptance,
or production transport integration have been verified. No OTA artifact.
