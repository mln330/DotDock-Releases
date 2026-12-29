CREATE TABLE IF NOT EXISTS dd_activation (
 scope TEXT NOT NULL, owner_hash TEXT NOT NULL, commission_id TEXT NOT NULL,
 subscription_id TEXT NOT NULL, generic_start INTEGER NOT NULL, expires_ms INTEGER NOT NULL,
 verified_ms INTEGER NOT NULL, state TEXT NOT NULL CHECK(state IN('armed','queued','used','revoked')),
 iv TEXT, ciphertext TEXT, PRIMARY KEY(scope,commission_id)
);
--> statement-breakpoint
CREATE TABLE IF NOT EXISTS dd_activation_outbox (
 scope TEXT NOT NULL, owner_hash TEXT NOT NULL, commission_id TEXT NOT NULL,
 request_id TEXT NOT NULL, event_id TEXT NOT NULL, created_ms INTEGER NOT NULL, expires_ms INTEGER NOT NULL,
 state TEXT NOT NULL CHECK(state IN('pending','leased','delivered','dead')),
 job_id TEXT, job_nonce TEXT, PRIMARY KEY(scope,commission_id), UNIQUE(scope,request_id)
);
