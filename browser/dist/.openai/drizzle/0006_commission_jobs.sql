-- Ephemeral commissioning only. Scope is independently owner-pinned.
CREATE TABLE IF NOT EXISTS dd_commission_jobs (
  scope TEXT PRIMARY KEY, owner_hash TEXT NOT NULL, job_id TEXT NOT NULL,
  nonce TEXT NOT NULL, expires_ms INTEGER NOT NULL, state TEXT NOT NULL CHECK(state IN ('queued','claimed','completed')),
  iv TEXT NOT NULL, ciphertext TEXT NOT NULL, receipt_iv TEXT, receipt_ciphertext TEXT
);
--> statement-breakpoint
CREATE TABLE IF NOT EXISTS dd_commission_replays (
  scope TEXT NOT NULL, nonce TEXT NOT NULL, expires_ms INTEGER NOT NULL, PRIMARY KEY(scope,nonce)
);
--> statement-breakpoint
CREATE TABLE IF NOT EXISTS dd_commission_proof (
  scope TEXT PRIMARY KEY, owner_hash TEXT NOT NULL, commission_id TEXT NOT NULL, verified_ms INTEGER NOT NULL, elapsed_ms INTEGER NOT NULL, expires_ms INTEGER NOT NULL
);

--> statement-breakpoint
CREATE TABLE IF NOT EXISTS dd_commission_attempts (scope TEXT NOT NULL, commission_id TEXT NOT NULL, expires_ms INTEGER NOT NULL, PRIMARY KEY(scope,commission_id));
