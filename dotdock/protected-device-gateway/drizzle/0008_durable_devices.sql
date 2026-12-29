-- Isolated production-candidate schema. Do not migrate commissioning Site.
CREATE TABLE IF NOT EXISTS durable_link (
 box TEXT PRIMARY KEY, owner TEXT NOT NULL,
 phase TEXT NOT NULL CHECK(phase IN ('pending','active','revoked')),
 offer_expires INTEGER NOT NULL, revision INTEGER NOT NULL,
 sealed TEXT NOT NULL, public_response TEXT NOT NULL,
 attempts INTEGER NOT NULL DEFAULT 0, activated_ms INTEGER,
 seq INTEGER NOT NULL DEFAULT 0, publish_id TEXT NOT NULL DEFAULT ''
);
CREATE INDEX IF NOT EXISTS durable_owner_phase ON durable_link(owner,phase);
CREATE TABLE IF NOT EXISTS durable_nonce (
 box TEXT NOT NULL REFERENCES durable_link(box), nonce TEXT NOT NULL,
 until_ms INTEGER NOT NULL, receipt_id TEXT NOT NULL, PRIMARY KEY(box,nonce)
);
CREATE TABLE IF NOT EXISTS durable_view (
 box TEXT PRIMARY KEY REFERENCES durable_link(box), seq INTEGER NOT NULL,
 expires INTEGER NOT NULL, wire TEXT NOT NULL
);
