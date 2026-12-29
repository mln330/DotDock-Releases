-- Optional independent owner-approved aggregate/public interest scope.
-- No plaintext content, event IDs, or private action titles.
CREATE TABLE protected_idle_grant (
 box TEXT PRIMARY KEY REFERENCES durable_link(box), owner TEXT NOT NULL,
 revision INTEGER NOT NULL, grant_id TEXT NOT NULL UNIQUE,
 mask INTEGER NOT NULL CHECK(mask BETWEEN 0 AND 3),
 action_digest TEXT NOT NULL, public_digest TEXT NOT NULL,
 topics TEXT NOT NULL, attestation_digest TEXT NOT NULL,
 changed_ms INTEGER NOT NULL
);
CREATE TABLE protected_idle_view (
 box TEXT PRIMARY KEY REFERENCES durable_link(box), grant_id TEXT NOT NULL,
 seq INTEGER NOT NULL, expires INTEGER NOT NULL, wire TEXT NOT NULL
);
CREATE INDEX protected_idle_expiry ON protected_idle_view(expires);
CREATE TRIGGER protected_idle_link_revoked
AFTER UPDATE OF phase ON durable_link WHEN NEW.phase='revoked' BEGIN
 DELETE FROM protected_idle_view WHERE box=NEW.box;
 UPDATE protected_idle_grant SET mask=0,action_digest='',public_digest='',topics='',attestation_digest='',changed_ms=CAST(strftime('%s','now') AS INTEGER)*1000 WHERE box=NEW.box AND owner=NEW.owner;
END;
