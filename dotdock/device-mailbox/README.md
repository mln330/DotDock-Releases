# Candidate device-only status mailbox (offline proof)
The current private ChatGPT Site already authenticates the original owner's Dot and stores
his sanitized snapshot. An ESP32 cannot present the interactive owner login,
and a broad Site service bearer is not a safe device credential. Do not give
the board a ChatGPT password, session cookie, API token or Site-wide bearer.

A possible independent outbound-only solution is a second, minimal HTTPS
mailbox endpoint, with no Dot/account authority or accessible plaintext.
The recommended finished QR flow uses P-256 ECDH: the device generates a key
pair and random 128-bit pairing ID, displaying only the public key and
temporary ID. The authenticated owner setup route supplies its own ephemeral
public key. Both sides derive the same shared seed, bind the transcript to
the opaque owner scope, and compare a short authentication code; separate
physical-device and signed-in owner confirmation is required. The private
key and shared secret are never sent in the QR. The current synthetic
commissioning path supplies scoped test keys over physical USB instead.
The shared seed derives distinct encryption, reader and writer keys; the
device-facing route has no account authority. The owner-private Dot
publishes bounded ciphertext with sequence/expiry. The board requests
ciphertext over HTTPS, authenticates/decrypts locally, checks expiry and
monotonic sequence, then runs its existing native status schema validator.
No inbound LAN endpoint. Cached snapshots can be fetched without model calls.

The original Node mailbox reference deliberately has no server or real user data.
The adjacent `site/` candidate and native ESP32 QA receiver test synthetic
device-originated request/reply transport, while `pairing-ecdh.mjs` tests the
public-key enrollment design and matching short codes. None is a production
pairing implementation or live user-account deployment. Its
synthetic fixture demonstrates key separation, encryption, replay refusal,
tamper/foreign-device rejection, expiry and revocation. Before any public
relay deployment: owner approval, exact supported private-to-relay auth path,
secure QR enrollment and rate limiting, authenticated registration and
revocation, HTTPS on device, bounded native implementation, persistent
anti-replay policy across device resets, real wrong-owner/cross-box tests,
TTL purge and actual device readback. Do not use this proof for private
account data until those gates pass. Live speech and automatic Dot wake
are separate platform/integration gates.
