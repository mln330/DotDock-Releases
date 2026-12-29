CREATE TABLE IF NOT EXISTS dd_commission_diagnostics (
 commission_id TEXT NOT NULL, stage TEXT NOT NULL, observed_ms INTEGER NOT NULL, reason TEXT NOT NULL,
 PRIMARY KEY(commission_id,stage)
);
