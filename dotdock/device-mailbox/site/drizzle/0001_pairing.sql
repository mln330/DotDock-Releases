-- Pairing is inactive until a separately authenticated owner and device
-- independently confirm. Keep keys encrypted and atomically consume offers.
CREATE TABLE pairing (pair_id TEXT PRIMARY KEY, owner_scope TEXT NOT NULL, expires INTEGER NOT NULL, revision INTEGER NOT NULL, phase TEXT NOT NULL CHECK(phase IN ('pending','active','revoked')), sealed TEXT NOT NULL);
--> statement-breakpoint
CREATE INDEX pairing_owner_phase ON pairing(owner_scope,phase,expires);
