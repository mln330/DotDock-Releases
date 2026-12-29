-- Secret callback configuration and signed jobs are encrypted with a
-- separate server-only wrapping key. No signing secret reaches the device.
CREATE TABLE paired_event_subscription (
 scope TEXT NOT NULL, owner_scope TEXT NOT NULL, box TEXT NOT NULL,
 subscription_id TEXT NOT NULL, expires INTEGER NOT NULL,
 state TEXT NOT NULL CHECK(state IN ('verifying','armed','used','revoked')),
 iv TEXT NOT NULL, ciphertext TEXT NOT NULL,
 PRIMARY KEY(scope,owner_scope,box)
);
--> statement-breakpoint
CREATE TABLE paired_event_job (
 scope TEXT NOT NULL, owner_scope TEXT NOT NULL, box TEXT NOT NULL,
 job_id TEXT NOT NULL, job_nonce TEXT NOT NULL, request_id TEXT NOT NULL,
 kind TEXT NOT NULL CHECK(kind IN ('verification','event')),
 expires INTEGER NOT NULL, state TEXT NOT NULL CHECK(state IN ('queued','leased','done','dead')),
 iv TEXT NOT NULL, ciphertext TEXT NOT NULL,
 receipt_iv TEXT, receipt_ciphertext TEXT,
 PRIMARY KEY(scope,owner_scope,box)
);
