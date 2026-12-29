-- Same durable_device revision gates all voice requests. Only requests expire.
CREATE TABLE IF NOT EXISTS durable_voice (
 request_id TEXT PRIMARY KEY, box TEXT NOT NULL REFERENCES durable_link(box),
 owner TEXT NOT NULL, revision INTEGER NOT NULL, scope TEXT NOT NULL UNIQUE,
 grant_id TEXT NOT NULL UNIQUE, recipient TEXT NOT NULL, worker_key_id TEXT NOT NULL,
 issued INTEGER NOT NULL, expires INTEGER NOT NULL,
 state TEXT NOT NULL CHECK(state IN ('requested','offered','uploading','uploaded','claimed','complete','revoked')),
 epk TEXT NOT NULL DEFAULT '', iv TEXT NOT NULL DEFAULT '', length INTEGER NOT NULL DEFAULT 0, cipher TEXT NOT NULL DEFAULT '',
 claim_receipt TEXT NOT NULL DEFAULT ''
);
CREATE INDEX IF NOT EXISTS durable_voice_active ON durable_voice(box,state,expires);
-- Revocation and expiry of a pending link erase dependent voice ciphertext.
CREATE TRIGGER IF NOT EXISTS durable_voice_link_revoked
AFTER UPDATE OF phase ON durable_link
WHEN NEW.phase='revoked'
BEGIN
 UPDATE durable_voice SET state='revoked',epk='',iv='',length=0,cipher=''
 WHERE box=NEW.box AND owner=NEW.owner AND state!='revoked';
END;
CREATE TABLE IF NOT EXISTS durable_voice_reply (
 request_id TEXT PRIMARY KEY REFERENCES durable_voice(request_id) ON DELETE CASCADE,
 box TEXT NOT NULL, owner TEXT NOT NULL, revision INTEGER NOT NULL, expires INTEGER NOT NULL,
 seq INTEGER NOT NULL, wire TEXT NOT NULL, spoken_digest TEXT NOT NULL,
 audio_state TEXT NOT NULL CHECK(audio_state IN ('waiting','ready','consumed','revoked')),
 audio_iv TEXT NOT NULL DEFAULT '', audio_cipher TEXT NOT NULL DEFAULT '',
 device_delivered INTEGER NOT NULL DEFAULT 0
);
CREATE TRIGGER IF NOT EXISTS durable_voice_reply_link_revoked
AFTER UPDATE OF phase ON durable_link
WHEN NEW.phase='revoked'
BEGIN
 UPDATE durable_voice_reply SET wire='',spoken_digest='',audio_iv='',audio_cipher='',audio_state='revoked',device_delivered=1 WHERE box=NEW.box AND owner=NEW.owner;
END;
CREATE TRIGGER IF NOT EXISTS durable_voice_reply_cancelled
AFTER UPDATE OF state ON durable_voice WHEN NEW.state='revoked'
BEGIN
 UPDATE durable_voice_reply SET wire='',spoken_digest='',audio_iv='',audio_cipher='',audio_state='revoked',device_delivered=1 WHERE request_id=NEW.request_id;
END;
