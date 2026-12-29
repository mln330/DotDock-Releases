-- Only a signed physical requested fixed public test can consume an explicit,
-- short owner-scoped diagnostic lease. No recording from the phone is allowed.
CREATE TABLE IF NOT EXISTS durable_voice_probe (
 box TEXT PRIMARY KEY REFERENCES durable_link(box), owner TEXT NOT NULL,
 revision INTEGER NOT NULL, sample TEXT NOT NULL CHECK(sample IN ('jupiter','pacific')),
 expires INTEGER NOT NULL, request_id TEXT NOT NULL DEFAULT ''
);
CREATE TRIGGER IF NOT EXISTS durable_probe_revoked AFTER UPDATE OF phase ON durable_link
WHEN NEW.phase='revoked' BEGIN DELETE FROM durable_voice_probe WHERE box=NEW.box; END;
