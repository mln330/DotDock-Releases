-- Optional independently approved dashboard. Never apply to a commissioning Site.
-- The work-only grant/view are independent and remain the default.
CREATE TABLE protected_dashboard_grant (
 box TEXT PRIMARY KEY REFERENCES durable_link(box), owner TEXT NOT NULL,
 revision INTEGER NOT NULL, grant_id TEXT NOT NULL UNIQUE,
 work_grant_id TEXT NOT NULL REFERENCES protected_work_grant(grant_id),
 consent_digest TEXT NOT NULL, attestation_digest TEXT NOT NULL,
 state TEXT NOT NULL CHECK(state IN ('active','revoked')),
 granted_ms INTEGER NOT NULL, changed_ms INTEGER NOT NULL
);
CREATE TABLE protected_dashboard_view (
 box TEXT PRIMARY KEY REFERENCES durable_link(box), grant_id TEXT NOT NULL,
 seq INTEGER NOT NULL, expires INTEGER NOT NULL, wire TEXT NOT NULL
);
CREATE INDEX protected_dashboard_expiry ON protected_dashboard_view(expires);
-- Account unlink automatically revokes and removes optional private ciphertext.
CREATE TRIGGER protected_dashboard_link_revoked
AFTER UPDATE OF phase ON durable_link WHEN NEW.phase='revoked' BEGIN
 UPDATE protected_dashboard_grant SET state='revoked', changed_ms=CAST(strftime('%s','now') AS INTEGER)*1000 WHERE box=NEW.box AND owner=NEW.owner;
 DELETE FROM protected_dashboard_view WHERE box=NEW.box;
END;
CREATE TRIGGER protected_dashboard_work_revoked
AFTER UPDATE OF state ON protected_work_grant WHEN NEW.state='revoked' BEGIN
 UPDATE protected_dashboard_grant SET state='revoked',changed_ms=NEW.changed_ms WHERE box=NEW.box AND owner=NEW.owner AND work_grant_id=NEW.grant_id;
 DELETE FROM protected_dashboard_view WHERE box=NEW.box;
END;
