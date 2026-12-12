"""Bounded CHEYON general replies; vehicle actions remain in actions.py."""
import re
import time
import requests
from difflib import SequenceMatcher

MODEL = 'qwen2.5:0.5b'
IDENTITY = 'I am CHEYON, your vehicle voice assistant, powered by a local Qwen language model.'
SYSTEM = ('You are CHEYON, a vehicle voice assistant. Answer the user directly in one or two short, clear English sentences. '
          'Do not repeat the question. If uncertain, say so. Do not invent live vehicle readings or claim to perform actions. '
          'Your assistant name is CHEYON. The underlying language model is Qwen.')

def normalized(text):
    return ' '.join(re.findall(r'[a-z0-9]+', text.lower()))

def canned(text):
    t = normalized(text)
    if t in {'who are you', 'what are you', 'what is your name', 'what s your name', 'tell me your name', 'introduce yourself', 'who are you cheyon', 'what is your identity'}:
        return IDENTITY
    if t in {'how are you', 'how are you doing', 'how are you cheyon'}:
        return 'I am ready to help. What would you like to know?'
    return None

def acceptable(question, answer):
    q, a = normalized(question), normalized(answer)
    if not a or a == q:
        return False
    if len(q) >= 10 and SequenceMatcher(None, q, a).ratio() >= .88:
        return False
    if re.match(r'^(?:i am|i m|my name is) (?:qwen|chatgpt)\b', a):
        return False
    return True

def general_reply(text):
    start = time.monotonic()
    try:
        text = ' '.join(str(text).split())[:400]
        if not text:
            return 'I could not hear a question. Please try again.'
        direct = canned(text)
        if direct:
            return direct
        with requests.Session() as session:
            session.trust_env = False
            # Two bounded attempts, same context and thread budget as V64.
            for attempt in range(2):
                system = SYSTEM if not attempt else SYSTEM + ' Give a factual answer rather than copying the input. If unclear, ask a short clarifying question.'
                r = session.post('http://127.0.0.1:11434/api/generate', json={
                    'model': MODEL, 'system': system, 'prompt': text,
                    'stream': False, 'keep_alive': -1,
                    'options': {'num_ctx': 1024, 'num_thread': 1, 'num_predict': 48, 'temperature': 0.2 if not attempt else 0.35}}, timeout=(2, 15))
                r.raise_for_status()
                reply = ' '.join(str(r.json().get('response', '') or '').split())
                reply = re.sub(r'[\x00-\x1f]', ' ', reply).strip()[:400]
                if acceptable(text, reply):
                    return reply
                print('OLLAMA REPLY REJECTED: empty, echo or identity', flush=True)
        return 'I did not understand that clearly. Could you ask in a different way?'
    except Exception as e:
        print('OLLAMA GENERAL FAILED', type(e).__name__, str(e)[:300], flush=True)
        return 'My general question service is temporarily unavailable. Vehicle commands still work.'
    finally:
        print('LLM seconds:', round(time.monotonic()-start, 2), flush=True)
