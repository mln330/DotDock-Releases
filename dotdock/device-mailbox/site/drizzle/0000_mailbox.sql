CREATE TABLE mailbox (box TEXT PRIMARY KEY, seq INTEGER NOT NULL, expires INTEGER NOT NULL, wire TEXT NOT NULL);
--> statement-breakpoint
CREATE TABLE nonce (box TEXT NOT NULL, nonce TEXT NOT NULL, expires INTEGER NOT NULL, PRIMARY KEY(box,nonce));
--> statement-breakpoint
CREATE TABLE request (box TEXT PRIMARY KEY, request_id TEXT NOT NULL, sample INTEGER NOT NULL, expires INTEGER NOT NULL, state TEXT NOT NULL);
