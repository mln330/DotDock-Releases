-- Device-authorized revoke acknowledgement survives lost responses and reboot.
-- Never store the old reader key or the request's bearer proof.
CREATE TABLE IF NOT EXISTS durable_unlink_receipt (
 box TEXT PRIMARY KEY REFERENCES durable_link(box),
 owner TEXT NOT NULL, proof_hash TEXT NOT NULL, receipt TEXT NOT NULL
);
