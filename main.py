import socket
import wave
import time
from datetime import datetime
import sounddevice as sd
import numpy as np
import scipy.io.wavfile as wav
import speech_recognition as sr
from gtts import gTTS
from pydub import AudioSegment
import pyttsx3
import google.generativeai as genai


import os
from transformers import BertTokenizer, BertForSequenceClassification
import torch
import joblib
                                                                                
model = BertForSequenceClassification.from_pretrained("career_bert_model", token="")
tokenizer = BertTokenizer.from_pretrained("career_bert_model",token="")
label_encoder = joblib.load("./career_label_encoder.pkl")

def predict_career(text):
    inputs = tokenizer(text, return_tensors="pt", truncation=True, padding=True)
    with torch.no_grad():
        outputs = model(**inputs)
        logits = outputs.logits
        predicted_class_id = logits.argmax().item()
        career = label_encoder.inverse_transform([predicted_class_id])[0]
        return f"Based on your input, a potential career path for you could be: {career}."




API_KEY=""

from gtts import gTTS 
from pydub import AudioSegment, effects
from pydub.utils import which
AudioSegment.converter = which("C:/Users/Divyansh/Downloads/ffmpeg-2025-04-14-git-3b2a9410ef-full_build/ffmpeg-2025-04-14-git-3b2a9410ef-full_build/bin/ffmpeg.exe")  # Or provide full path like: "C:\\ffmpeg\\bin\\ffmpeg.exe"
AudioSegment.ffprobe = which("C:/Users/Divyansh/Downloads/ffmpeg-2025-04-14-git-3b2a9410ef-full_build/ffmpeg-2025-04-14-git-3b2a9410ef-full_build/bin/ffprobe.exe")


def text_to_speech(text_output, slowdown_factor=0.93, volume_gain_db=12.0):  
    mytext = text_output
    language = 'en'

    tts = gTTS(text=mytext, lang=language, slow=False) 
    tts.save('sample.mp3')

    sound = AudioSegment.from_mp3("sample.mp3")

    sound = sound.set_channels(1)           
    sound = sound.set_frame_rate(16000)           
    sound = sound.set_sample_width(2)       
    sound = effects.normalize(sound)      

    sound = effects.compress_dynamic_range(sound, threshold=-30.0, ratio=4.0, attack=5.0, release=50.0) 
    sound = sound.high_pass_filter(350)    
    sound = sound.low_pass_filter(6500)     

    sound = sound._spawn(sound.raw_data, overrides={
        "frame_rate": int(sound.frame_rate * slowdown_factor)
    }).set_frame_rate(16000)

    sound = sound.apply_gain(volume_gain_db)

    sound.export("output.wav", format="wav", parameters=["-ar", "16000", "-ac", "1", "-sample_fmt", "s16"])


client = genai.configure(api_key=API_KEY)

def generate_text(text_input):
    return predict_career(text_input)



def transcribe_audio(filename):
    recognizer = sr.Recognizer()
    with sr.AudioFile(filename) as source:
        audio_data = recognizer.record(source)
        try:
            text = recognizer.recognize_google(audio_data)
            print(f"Transcribed text: {text}")
            return text
        except sr.UnknownValueError:
            print("Speech recognition could not understand the audio")
        except sr.RequestError:
            print("Could not request results; check internet connection")


SAMPLE_RATE = 16000
CHANNELS = 1
SAMPLE_WIDTH = 2
CHUNK_SIZE = 1024
BYTES_PER_MS = SAMPLE_RATE * SAMPLE_WIDTH // 1000

server_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
server_socket.bind(('0.0.0.0', 3000))
server_socket.listen(1)
print("🎧 Server is ready for ESP32...\n")

while True:
    print("📡 Waiting for a new ESP32 connection...")
    conn, addr = server_socket.accept()
    print(f"✅ Connected: {addr}")
    
    filename = datetime.now().strftime("output_%Y%m%d_%H%M%S.wav")
    with wave.open(filename, 'wb') as wav_file:
        wav_file.setnchannels(CHANNELS)
        wav_file.setsampwidth(SAMPLE_WIDTH)
        wav_file.setframerate(SAMPLE_RATE)

        print("🎙️ Receiving audio from ESP32...")
        audio_data = b""

        try:
            while True:
                data = conn.recv(CHUNK_SIZE)
                if b"END\n" in data:
                    print("📴 Reached END marker from ESP32.")
                    audio_data += data.split(b"END\n")[0]
                    wav_file.writeframes(data.split(b"END\n")[0])
                    break
                audio_data += data
                wav_file.writeframes(data)
        except Exception as e:
            print("❌ Error during receiving:", e)

    print(f"💾 Saved recording as {filename}")
    try:
        text_input=transcribe_audio(filename)
        text_output=generate_text(text_input)
        print(f"Text output: ${text_output}")
        
    except Exception as e:
        text_output="There is problem occured in microphone from client side. Check it."
    text_to_speech(text_output)
    try:
        print("📨 Sending READY_TO_STREAM to ESP32...")
        conn.sendall(b"READY_TO_STREAM\n")
        time.sleep(0.5) 

        print("📤 Streaming Gemini's response audio back to ESP32...")

        with wave.open("output.wav", 'rb') as f:
            output_data = f.readframes(f.getnframes())

        for i in range(0, len(output_data), CHUNK_SIZE):
            chunk = output_data[i:i + CHUNK_SIZE]
            conn.sendall(chunk)
            time.sleep(len(chunk) / BYTES_PER_MS / 1000.0)
        print("✅ Finished streaming back to ESP32.")
    except Exception as e:
        print("❌ Error while sending back:", e)

    conn.close()
    print("🔌 Connection closed.\n")
