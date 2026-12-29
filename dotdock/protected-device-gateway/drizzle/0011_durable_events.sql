-- Renewable owner-authorized event subscription; no audio or transcripts in outbox.
CREATE TABLE IF NOT EXISTS durable_event_subscription (
 box TEXT PRIMARY KEY REFERENCES durable_link(box),owner TEXT NOT NULL,revision INTEGER NOT NULL,
 subscription_id TEXT NOT NULL,expires INTEGER NOT NULL,state TEXT NOT NULL CHECK(state IN ('verifying','armed','revoked')),
 wrapped TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS durable_event_outbox (
 request_id TEXT PRIMARY KEY REFERENCES durable_voice(request_id) ON DELETE CASCADE,
 box TEXT NOT NULL,owner TEXT NOT NULL,revision INTEGER NOT NULL,event_id TEXT NOT NULL UNIQUE,
 expires INTEGER NOT NULL,state TEXT NOT NULL CHECK(state IN ('queued','dispatching','delivered','failed','revoked'))
);
CREATE TRIGGER IF NOT EXISTS durable_voice_events_queue AFTER UPDATE OF state ON durable_voice
WHEN NEW.state='uploaded' AND OLD.state='uploading'
BEGIN
 INSERT OR IGNORE INTO durable_event_outbox(request_id,box,owner,revision,event_id,expires,state)
 SELECT NEW.request_id,NEW.box,NEW.owner,NEW.revision,'evt_'||NEW.request_id,MIN(NEW.expires,s.expires),'queued'
 FROM durable_event_subscription s JOIN durable_link l ON l.box=s.box
 WHERE s.box=NEW.box AND s.owner=NEW.owner AND s.revision=NEW.revision AND s.state='armed' AND s.expires>NEW.issued AND l.phase='active' AND l.revision=NEW.revision;
END;
CREATE TRIGGER IF NOT EXISTS durable_event_link_revoked AFTER UPDATE OF phase ON durable_link
WHEN NEW.phase='revoked'
BEGIN
 UPDATE durable_event_subscription SET state='revoked',wrapped='' WHERE box=NEW.box;
 UPDATE durable_event_outbox SET state='revoked' WHERE box=NEW.box;
END;
CREATE TRIGGER IF NOT EXISTS durable_event_voice_revoked AFTER UPDATE OF state ON durable_voice
WHEN NEW.state='revoked'
BEGIN
 UPDATE durable_event_outbox SET state='revoked' WHERE request_id=NEW.request_id;
END;
