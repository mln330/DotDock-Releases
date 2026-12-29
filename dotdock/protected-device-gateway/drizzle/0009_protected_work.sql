-- Separate protected device gateway only. Never install on public commissioning.
CREATE TABLE protected_work_grant (
 box TEXT PRIMARY KEY REFERENCES durable_link(box), owner TEXT NOT NULL,
 revision INTEGER NOT NULL, grant_id TEXT NOT NULL UNIQUE,
 consent_digest TEXT NOT NULL, attestation_digest TEXT NOT NULL,
 state TEXT NOT NULL CHECK(state IN ('active','revoked')),
 granted_ms INTEGER NOT NULL, changed_ms INTEGER NOT NULL
);
CREATE TABLE protected_work_view (
 box TEXT PRIMARY KEY REFERENCES durable_link(box), grant_id TEXT NOT NULL,
 seq INTEGER NOT NULL, expires INTEGER NOT NULL, wire TEXT NOT NULL
);
CREATE INDEX protected_work_expiry ON protected_work_view(expires);
CREATE TRIGGER protected_work_link_revoked
AFTER UPDATE OF phase ON durable_link WHEN NEW.phase='revoked' BEGIN
 UPDATE protected_work_grant SET state='revoked', changed_ms=CAST(strftime('%s','now') AS INTEGER)*1000 WHERE box=NEW.box AND owner=NEW.owner;
 DELETE FROM protected_work_view WHERE box=NEW.box;
END;
