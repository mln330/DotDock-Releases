-- Existing voice grants and upload-triggered outbox remain compatible.
ALTER TABLE durable_event_outbox ADD COLUMN prewake INTEGER NOT NULL DEFAULT 0;
--> statement-breakpoint
ALTER TABLE durable_event_outbox ADD COLUMN wait_count INTEGER NOT NULL DEFAULT 0;
--> statement-breakpoint
ALTER TABLE durable_event_outbox ADD COLUMN wait_started INTEGER NOT NULL DEFAULT 0;
--> statement-breakpoint
ALTER TABLE durable_event_outbox ADD COLUMN ready_at INTEGER NOT NULL DEFAULT 0;
--> statement-breakpoint
ALTER TABLE durable_event_outbox ADD COLUMN subscription_id TEXT NOT NULL DEFAULT '';
--> statement-breakpoint
CREATE TRIGGER durable_voice_prewake_ready AFTER UPDATE OF state ON durable_voice
WHEN NEW.state='uploaded' AND OLD.state='uploading'
BEGIN
 UPDATE durable_event_outbox SET ready_at=CAST(strftime('%s','now') AS INTEGER)*1000+CAST(substr(strftime('%f','now'),4,3) AS INTEGER)
 WHERE request_id=NEW.request_id AND prewake=1 AND box=NEW.box AND owner=NEW.owner AND revision=NEW.revision;
END;
--> statement-breakpoint
CREATE TRIGGER durable_voice_prewake_erase_failed AFTER UPDATE OF state ON durable_event_outbox
WHEN NEW.prewake=1 AND NEW.state IN ('failed','revoked')
BEGIN
 UPDATE durable_voice SET epk='',iv='',length=0,cipher=''
 WHERE request_id=NEW.request_id AND box=NEW.box AND owner=NEW.owner AND revision=NEW.revision
 AND state IN ('requested','offered','uploading','uploaded');
END;
