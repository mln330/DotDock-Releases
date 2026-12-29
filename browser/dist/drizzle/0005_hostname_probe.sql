CREATE TABLE IF NOT EXISTS dd_hostname_probes (
  probe_id TEXT PRIMARY KEY, owner_hash TEXT NOT NULL, callback_host TEXT NOT NULL,
  observed_ms INTEGER NOT NULL, expires_ms INTEGER NOT NULL
);
