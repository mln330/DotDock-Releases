#!/usr/bin/env python3
"""Bounded offline voice adapter. No HTTP, provider keys, browser speech API or recording persistence.
Caller must first authorize a one-shot owner/device-bound grant; no raw transcripts logged.
"""
import io, json, math, os, pathlib, struct, subprocess, sys, wave
# ONNX Runtime 1.32 POSIX telemetry initializes at import, before its
# Python API can opt out. Latch the upstream full opt-out first.
os.environ["ORT_DISABLE_TELEMETRY"]="1"
ROOT=pathlib.Path(__file__).resolve().parent
RATE=16000
MIN_SAMPLES=1600
MAX_SAMPLES=160000
MAX_WAV=44+MAX_SAMPLES*2
def decode(data):
    if not (44+MIN_SAMPLES*2<=len(data)<=MAX_WAV) or len(data)%2: raise ValueError("size")
    if data[:4]!=b"RIFF" or data[8:16]!=b"WAVEfmt " or data[36:40]!=b"data": raise ValueError("header")
    if struct.unpack_from("<I",data,4)[0]!=len(data)-8 or struct.unpack_from("<I",data,40)[0]!=len(data)-44: raise ValueError("length")
    if struct.unpack_from("<IHHIIHH",data,16)!=(16,1,1,RATE,RATE*2,2,16): raise ValueError("format")
    return memoryview(data)[44:]
def wav(pcm):
    if len(pcm)%2 or len(pcm)>RATE*2*20: raise ValueError("speech output size")
    return struct.pack("<4sI4s4sIHHIIHH4sI",b"RIFF",36+len(pcm),b"WAVE",b"fmt ",16,1,1,RATE,RATE*2,2,16,b"data",len(pcm))+pcm
class Recognizer:
    def __init__(self):
        # The VAD creates an ONNX Runtime session lazily. Disable its
        # platform telemetry before importing faster-whisper or creating
        # any session; failure (including API missing) fails closed.
        import onnxruntime
        onnxruntime.disable_telemetry_events()
        from faster_whisper import WhisperModel
        self.model=WhisperModel(str(ROOT/"model"),device="cpu",compute_type="int8",cpu_threads=2,num_workers=1,local_files_only=True)
    def transcribe(self,data):
        import numpy as np
        samples=np.frombuffer(decode(data),dtype="<i2").astype(np.float32)/32768
        rms=float(np.sqrt(np.mean(samples*samples)))
        if os.getenv("DD_TIMING")=="1":
            # Only broad signal diagnostics, no samples, transcript or recording persistence.
            band="very_low" if rms<0.002 else "quiet" if rms<0.008 else "normal"
            print(f"TIMING ASR audio_duration_ms={len(samples)*1000//RATE} signal={band}",file=sys.stderr,flush=True)
        if rms<0.002: return None
        # Improve quiet real microphone input without raising noise-only input
        # past the minimum signal gate. Keep the same conservative VAD and
        # confidence thresholds; do not force a transcript from silence.
        if rms<0.02:
            gain=min(3.0,0.02/rms)
            samples=np.clip(samples*gain,-1.0,1.0)
        segments,_=self.model.transcribe(samples,language="en",beam_size=3,temperature=0,condition_on_previous_text=False,without_timestamps=True,vad_filter=True,
            vad_parameters={"min_speech_duration_ms":150,"min_silence_duration_ms":250,"speech_pad_ms":150})
        ss=list(segments)
        if not ss or any(s.no_speech_prob>0.75 or s.avg_logprob < -1.2 for s in ss): return None
        text=" ".join(s.text.strip() for s in ss).strip()
        # Model text is untrusted; transport must submit as user-provided content only.
        if not text or len(text.encode("utf-8"))>500 or any(ord(c)<32 or ord(c)==127 for c in text):return None
        return text
def speak(text):
    if not isinstance(text,str) or not text.strip() or len(text.encode("utf-8"))>300 or any(ord(c)<32 or ord(c)==127 for c in text):raise ValueError("speech text")
    # Anonymous seekable memory file keeps text out of argv and persistent disk.
    fd=os.memfd_create("dotdock-tts",os.MFD_CLOEXEC)
    try:
        os.write(fd,text.encode("utf-8"));os.lseek(fd,0,os.SEEK_SET)
        args=["ffmpeg","-nostdin","-v","error","-f","lavfi","-i",f"flite=textfile=/proc/self/fd/{fd}:voice=slt","-t","20","-ar",str(RATE),"-ac","1","-f","s16le","pipe:1"]
        p=subprocess.run(args,pass_fds=(fd,),stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,timeout=15,check=True)
    finally:os.close(fd)
    if not p.stdout:raise ValueError("empty speech")
    return wav(p.stdout)
def main():
    if len(sys.argv)!=2 or sys.argv[1] not in ("asr","tts"):return 2
    try:
        if sys.argv[1]=="asr":
            data=sys.stdin.buffer.read(MAX_WAV+1);decode(data)
            text=Recognizer().transcribe(data)
            sys.stdout.write(json.dumps({"recognized":bool(text),"text":text},ensure_ascii=False)+"\n")
        else:sys.stdout.buffer.write(speak(sys.stdin.buffer.read(301).decode("utf-8","strict")))
        return 0
    except Exception:
        # Never echo input or transcript on failure.
        print("VOICE_ENGINE_REJECTED",file=sys.stderr);return 1
if __name__=="__main__":raise SystemExit(main())
