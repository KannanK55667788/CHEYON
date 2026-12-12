import json
import re
import time
import collections
import os
import threading
from pathlib import Path
from actions import dispatch_text, runtime
import requests
import numpy as np
import sounddevice as sd
from faster_whisper import WhisperModel
from piper.voice import PiperVoice
from actions import execute_action

OLLAMA_URL = "http://localhost:11434/api/chat"
MODEL_NAME = os.environ.get("CHEYON_MODEL", "qwen2.5:1.5b")

# Wake only on a Cheyon-like word, not every occurrence of hey.
WAKE_WORDS = ["cheyon", "cheyenne", "chey on", "cheon", "shayon", "sayon", "see you on"]

EXIT_PHRASES = ["thank you", "thanks", "bye", "goodbye", "that's all", "stop", "go to sleep"]

SYSTEM_PROMPT = """You are Cheyon, a local automotive assistant. Reply as JSON only. For general questions use {"action":"chat","reply":"short spoken answer"}. For real controls use a single action: media_play, media_pause, media_next, media_previous, now_playing, get_eta, get_road, get_speed, get_rpm, get_battery, get_fuel, get_gear, get_time, get_weather, get_vehicle_status, cancel_navigation, open_screen (value home/navigation/media/settings/weather/assistant), set_theme (value dark/light), set_brightness (value 10-100), set_volume (value 0-100), volume_up, volume_down, mute, unmute. If asked to navigate to a destination, make calls, tune radio, or play a named track, use the corresponding action and value; the dispatcher will explain if unsupported. Never invent live vehicle data, claim control of motor/steering/brakes, or generate shell commands. Keep replies brief."""

def is_wake_triggered(clean_text: str) -> bool:
    return any(re.search(r"\b"+re.escape(w)+r"\b",clean_text) for w in WAKE_WORDS)

def clean_for_speech(text: str) -> str:
    text = re.sub(r"[*#_`~•\-]+", " ", text)
    return re.sub(r"\s+", " ", text).strip()

def normalize_audio(audio: np.ndarray) -> np.ndarray:
    peak = np.max(np.abs(audio))
    if peak > 0.005:
        audio = audio * (0.75 / peak)
    return audio.astype(np.float32)

def ask_ollama(chat_history: list, wait_timeout=30) -> tuple[dict, str]:
    messages = [{"role": "system", "content": SYSTEM_PROMPT}] + chat_history[-8:]
    payload = {
        "model": MODEL_NAME,
        "messages": messages,
        "stream": False,
        "keep_alive": "30s",
        "format": "json",
        "options": {
            "temperature": 0.2,
            "num_ctx": 1024,
            "num_thread": 2,
            "num_predict": 100
        }
    }
    response = requests.post(OLLAMA_URL, json=payload, timeout=wait_timeout)
    response.raise_for_status()
    raw_text = response.json().get("message", {}).get("content", "{}").strip()
    match = re.search(r"\{.*\}", raw_text, re.DOTALL)
    if match:
        try:
            return json.loads(match.group(0)), raw_text
        except json.JSONDecodeError:
            pass
    return {"action": "chat", "reply": raw_text or "Sorry, could you say that again?"}, raw_text

def speak(text: str, voice: PiperVoice):
    spoken_text = clean_for_speech(text)
    print(f"Cheyon: {spoken_text}")
    runtime.set("speaking",0.04)
    chunks = list(voice.synthesize(spoken_text))
    if chunks:
        audio_data = b"".join(chunk.audio_int16_bytes for chunk in chunks)
        samples = np.frombuffer(audio_data, dtype=np.int16)
        runtime.set("speaking",float(np.sqrt(np.mean((samples.astype(np.float32)/32768)**2))))
        sd.play(samples, samplerate=chunks[0].sample_rate)
        sd.wait()
    # Brief pause so speaker echo clears before microphone listens again
    time.sleep(0.3)
    runtime.set("idle",0)

def wait_for_cheyon(stt_model: WhisperModel, fs=16000):
    print("\n[Standby] Say Cheyon to activate...")
    runtime.set("idle",0)
    ring_buffer = collections.deque(maxlen=int(fs * 2.2))
    ring_lock = threading.Lock()

    def callback(indata, frames, time_info, status):
        with ring_lock:
            ring_buffer.extend(indata[:, 0])

    with sd.InputStream(samplerate=fs, channels=1, dtype="float32", callback=callback):
        while True:
            time.sleep(0.8)
            if len(ring_buffer) < fs * 1.2:
                continue

            with ring_lock:
                audio_chunk = np.array(list(ring_buffer), dtype=np.float32)
            if np.sqrt(np.mean(audio_chunk**2)) < 0.009:
                continue

            audio_chunk = normalize_audio(audio_chunk)

            segments, _ = stt_model.transcribe(
                audio_chunk,
                beam_size=1,
                vad_filter=True,
                condition_on_previous_text=False
            )
            heard = " ".join([seg.text for seg in segments]).strip().lower()
            clean_heard = re.sub(r"[^\w\s]", "", heard).strip()

            if not clean_heard:
                continue

            print(f"  [Heard]: '{clean_heard}'")

            if is_wake_triggered(clean_heard):
                print("  >>> Cheyon Activated! <<<")
                return

def record_follow_up(fs=16000, wait_to_start=8.0, max_speech=7.0, silence_timeout=1.2) -> np.ndarray | None:
    """
    Waits up to 8 seconds for the user to start a follow-up question,
    then records until 1.2 seconds of silence after they finish speaking.
    """
    runtime.set("listening",0.02)
    chunk_samples = int(fs * 0.15)
    recorded = []
    pre_buffer = collections.deque(maxlen=3)  # Captures first 0.45s before threshold triggers
    speech_started = False
    silent_chunks = 0
    wait_chunks = 0

    max_wait_chunks = int(wait_to_start / 0.15)
    max_silent_chunks = int(silence_timeout / 0.15)
    max_speech_chunks = int(max_speech / 0.15)

    with sd.InputStream(samplerate=fs, channels=1, dtype="float32", blocksize=chunk_samples) as stream:
        while True:
            chunk, _ = stream.read(chunk_samples)
            mono = chunk[:, 0]
            rms = np.sqrt(np.mean(mono**2))
            runtime.set("listening",float(rms))

            if not speech_started:
                pre_buffer.append(mono)
                if rms > 0.008:
                    speech_started = True
                    recorded.extend(pre_buffer)
                    silent_chunks = 0
                else:
                    wait_chunks += 1
                    if wait_chunks >= max_wait_chunks:
                        return None
            else:
                recorded.append(mono)
                if rms > 0.008:
                    silent_chunks = 0
                else:
                    silent_chunks += 1
                    if silent_chunks >= max_silent_chunks or len(recorded) >= max_speech_chunks:
                        break

    if not recorded:
        return None
    return normalize_audio(np.concatenate(recorded))

if __name__ == "__main__":
    if os.environ.get("CHEYON_INPUT_DEVICE") or os.environ.get("CHEYON_OUTPUT_DEVICE"):
        sd.default.device=(int(os.environ["CHEYON_INPUT_DEVICE"]) if os.environ.get("CHEYON_INPUT_DEVICE") else sd.default.device[0],int(os.environ["CHEYON_OUTPUT_DEVICE"]) if os.environ.get("CHEYON_OUTPUT_DEVICE") else sd.default.device[1])
    sd.check_input_settings(channels=1,samplerate=16000,dtype="float32")
    print("1. Warming up Ollama brain...")
    try:
        ask_ollama([{"role": "user", "content": "hello"}], wait_timeout=45)
    except Exception as e:
        print("Ollama unavailable; fixed commands still work:", e)

    print("2. Loading Fast English Whisper Engine (base.en)...")
    stt_model = WhisperModel("base.en", device="cpu", compute_type="int8", cpu_threads=2, num_workers=1, download_root=os.environ.get("CHEYON_WHISPER_CACHE", "whisper-cache"))

    print("3. Loading English Piper Voice...")
    voice = PiperVoice.load(str(Path(__file__).parent / "models/en_US-lessac-medium.onnx"))
    runtime.start()

    speak("Hey there! Cheyon is ready whenever you need me.", voice)

    while True:
        wait_for_cheyon(stt_model)
        speak("Yes, I'm listening.", voice)

        chat_history = []

        # Continuous multi-turn loop — stays active for follow-ups!
        while True:
            print("[Listening for command or follow-up (8s window)...]")
            audio_np = record_follow_up(wait_to_start=8.0, max_speech=7.0, silence_timeout=1.2)

            if audio_np is None:
                print("[8s idle timeout — returning to Standby]")
                break

            segments, _ = stt_model.transcribe(
                audio_np,
                beam_size=2,
                vad_filter=True,
                condition_on_previous_text=False
            )
            user_text = " ".join([seg.text for seg in segments]).strip()
            print(f"You: '{user_text}'")

            if not user_text:
                continue

            chat_history.append({"role": "user", "content": user_text})
            intent, raw_assistant_msg = ask_ollama(chat_history)
            chat_history.append({"role": "assistant", "content": raw_assistant_msg})
            print(f"Intent: {intent}")

            if intent.get("action") == "chat":
                reply = intent.get("reply", "I'm here to help!")
            else:
                reply = execute_action(intent)

            speak(reply, voice)

            if user_text.lower().strip(" .!?") in EXIT_PHRASES:
                print("[Conversation ended — returning to Standby]")
                break
