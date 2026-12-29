-- Internal synthetic-only event queue; do not arm from a public device route.
CREATE TABLE paired_event_arm (
 scope TEXT NOT NULL, owner_scope TEXT NOT NULL, box TEXT NOT NULL,
 subscription_id TEXT NOT NULL, verified_ms INTEGER NOT NULL, expires INTEGER NOT NULL,
 state TEXT NOT NULL CHECK(state IN ('armed','queued','revoked','used')),
 PRIMARY KEY(scope,owner_scope,box)
);
--> statement-breakpoint
CREATE TABLE paired_event_outbox (
 scope TEXT NOT NULL, owner_scope TEXT NOT NULL, box TEXT NOT NULL,
 request_id TEXT NOT NULL, event_id TEXT NOT NULL UNIQUE,
 created_ms INTEGER NOT NULL, expires INTEGER NOT NULL,
 state TEXT NOT NULL CHECK(state IN ('pending','leased','delivered','dead')),
 PRIMARY KEY(scope,owner_scope,box)
);
