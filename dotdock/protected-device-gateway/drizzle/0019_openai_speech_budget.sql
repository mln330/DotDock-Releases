CREATE TABLE IF NOT EXISTS durable_openai_audio_budget (
 request_id TEXT NOT NULL,
 phase TEXT NOT NULL CHECK(phase IN ('asr','tts')),
 day TEXT NOT NULL,
 box TEXT NOT NULL,
 reserved_ms INTEGER NOT NULL,
 PRIMARY KEY(request_id,phase)
);
