ALTER TABLE dd_activation ADD COLUMN qa_synthetic INTEGER NOT NULL DEFAULT 0 CHECK(qa_synthetic IN(0,1));
--> statement-breakpoint
ALTER TABLE dd_activation_outbox ADD COLUMN qa_synthetic INTEGER NOT NULL DEFAULT 0 CHECK(qa_synthetic IN(0,1));
