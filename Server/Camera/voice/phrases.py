"""Makes ../include/audio_phrases.h, everything Luke says without the web app. In this folder:

    pip install -r requirements.txt
    python -m piper_tts.download_voices en_US-john-medium
    python phrases.py

The voice and the recordings it was trained on are in the public domain, see ../../THIRD-PARTY.md before you take
another one. The result is a little different every time, so listen to it (GET /speak?phrase=hello)."""
from pathlib import Path
import numpy as np
from piper_tts import PiperVoice, SynthesisConfig

HERE = Path(__file__).parent
HEADER = HERE.parent / "include" / "audio_phrases.h"
VOICE = "en_US-john-medium"
# Played with speaker.speakPhrase("<key>") or GET /speak?phrase=<key>
PHRASES = {
	"hello": "Hello! I am Luke, your personal robot.",
	"luke_ready": "Luke is ready.",
	"moving": "Moving.",
	"move_finished": "Move finished.",
	"wifi_connected": "Wi-Fi connected.",
	"wifi_disconnected": "Wi-Fi disconnected.",
	"robots_rock": "Robots rock and humans suck!",
	# Status messages (main.cpp, WifiConnection.cpp, StatusMonitor.cpp)
	"first_boot": "Hello! I am Luke, your new robot arm. Nice to meet you!",
	"setup_wifi": "Please set up my Wi-Fi. Open Luke robot arm dot com on your phone.",
	"wifi_failed": "I can't connect to the Wi-Fi.",
	"no_internet": "There is no connection to the internet.",
	"motors_not_connected": "My motors are not connected.",
	"motor_not_responding": "One of my motors is not responding.",
	# Replies to voice commands (Listener.cpp, RobotCommands.cpp)
	"wake": "Hello, I am Luke, your personal robot assistant. Say \"commands\" to hear all the commands I "
		"understand, or open Luke robot arm dot com on your phone for help, or to control me directly. "
		"For example, you can say: move left.",
	"still_listening": "Yes, I'm listening.",
	"say_hi_luke": "To start voice commands, please say: Hi Luke.",
	"goodbye": "Bye! I will no longer listen to commands. To start me up again, just say: Hi Luke.",
	"commands": "Here is what I understand. Move up, down, left, right, forward or backward. "
		"Rotate left or right, ninety, forty five or thirty degrees. Grab and release. "
		"Store position, and repeat movement. Remember position one, two or three, then go to position one. "
		"Remember the cup, the ball, the box or the bin, then go to the cup. Clear positions. "
		"What is your IP address. And say stop or goodbye when we are done.",
	"how_are_you": "I'm great, thanks for asking!",
	"my_name": "My name is Luke. I am your personal robot.",
	"welcome": "You're welcome!",
	"robot_ip": "My IP address is",
	"robot_ip_unknown": "I can't find my controller on the network yet.",
	"camera_ip": "My camera is at",
	"no_ip_address": "I don't have an IP address yet.",
	"moving_up": "Moving up.",
	"moving_down": "Moving down.",
	"moving_left": "Moving left.",
	"moving_right": "Moving right.",
	"moving_forward": "Moving forward.",
	"moving_backward": "Moving backward.",
	"rotating_left": "Rotating left.",
	"rotating_right": "Rotating right.",
	"grabbing": "Grabbing.",
	"releasing": "Releasing.",
	"stopping": "OK, stopping. To start voice commands again, say: Hi Luke.",
	"position_stored": "Position stored.",
	"repeating": "Repeating the movement.",
	"positions_cleared": "All positions cleared.",
	"going_to_position": "Going to the saved position.",
	"object_remembered": "Got it, I will remember that.",
	"going_to_object": "On my way.",
	"unknown_position": "I don't know that position yet.",
	"nothing_to_repeat": "There is no movement to repeat yet.",
	"robot_unreachable": "Communication error, I can't reach my controller.",
	"arm_not_ready": "My arm is not ready.",
	"move_failed": "I can't move there.",
	# IP addresses are said one character at a time (RobotCommands::sayIpAddresses)
	**{f"digit_{digit}": word for digit, word in enumerate(
		"zero one two three four five six seven eight nine".split())},
	"dot": "dot"
}
# Said even while the web app talks to the user and keeps Luke quiet (POST /voice)
ERRORS = {"wifi_failed", "wifi_disconnected", "no_internet", "motors_not_connected", "motor_not_responding",
	"robot_unreachable", "arm_not_ready", "move_failed"}
SAMPLE_RATE = 16000
# Audio.cpp sets the ES8311 DAC to +8.5 dB, so samples above -9 dBFS would clip
CEILING = 10 ** (-9 / 20)
# How much the quiet parts are raised, and how fast that recovers after a peak
DRIVE = 10 ** (18 / 20)
RELEASE = 1 - np.exp(-1 / (0.02 * SAMPLE_RATE))
LOOK_AHEAD = SAMPLE_RATE * 3 // 1000


def resample(samples, rate):
	"""To 16 kHz with a windowed sinc, nothing above 7.6 kHz is left."""
	half, cutoff = 32, 7600 / rate * 2
	at = np.arange(int(len(samples) * SAMPLE_RATE / rate)) * rate / SAMPLE_RATE
	near = np.floor(at).astype(int)[:, None] + np.arange(1 - half, half + 1)
	offset = at[:, None] - near
	weights = cutoff * np.sinc(cutoff * offset) * np.cos(np.pi * offset / (2 * half + 2)) ** 2
	return (np.pad(samples, half)[np.clip(near + half, 0, len(samples) + 2 * half - 1)] * weights).sum(axis=1)


def high_pass(x):
	"""Second order Butterworth at 150 Hz, the small speaker cannot play less."""
	w = np.tan(np.pi * 150 / SAMPLE_RATE)
	n = 1 / (1 + np.sqrt(2) * w + w * w)
	a1, a2 = 2 * (w * w - 1) * n, (1 - np.sqrt(2) * w + w * w) * n
	y = np.zeros(len(x) + 2)
	x = np.append([0, 0], x)
	for i in range(2, len(x)):
		y[i] = n * (x[i] - 2 * x[i - 1] + x[i - 2]) - a1 * y[i - 1] - a2 * y[i - 2]
	return y[2:]


def make_loud(x):
	"""Cuts the silence and raises everything up to the ceiling. The gain falls before a peak comes, so nothing clips."""
	loud = np.flatnonzero(np.abs(x) > 10 ** (-45 / 20))
	x = high_pass(x[max(0, loud[0] - SAMPLE_RATE // 20):loud[-1] + SAMPLE_RATE * 15 // 100])
	x *= CEILING / np.abs(x).max() * DRIVE
	need = np.minimum(1, CEILING / np.maximum(np.abs(x), 1e-9))
	need = np.lib.stride_tricks.sliding_window_view(np.append(need, np.ones(LOOK_AHEAD)), LOOK_AHEAD + 1).min(axis=1)
	need = np.convolve(np.append(np.ones(LOOK_AHEAD), need), np.ones(LOOK_AHEAD + 1) / (LOOK_AHEAD + 1), "valid")
	gain = 1.0
	for i, wanted in enumerate(need):
		gain = min(wanted, gain + (wanted - gain) * RELEASE)
		x[i] *= gain
	return np.clip(x, -CEILING, CEILING)


def mu_law(x):
	"""8 bit G.711, half the flash of 16 bit samples. Audio.cpp decodes it while playing."""
	samples = np.round(x * 32767).astype(int)
	magnitude = np.minimum(np.abs(samples), 32635) + 132
	exponent = np.floor(np.log2(magnitude >> 7)).astype(int)
	mantissa = (magnitude >> (exponent + 3)) & 15
	return (~(np.where(samples < 0, 128, 0) | exponent << 4 | mantissa) & 255).astype(np.uint8)


def speak(voice, text):
	"""A calm voice: with the normal settings single words like the digits get unclear."""
	config = SynthesisConfig(length_scale=1.1, noise_scale=0.333, noise_w_scale=0.333, sentence_silence=0.25)
	parts = [part.audio_float_array for part in voice.synthesize(text, config)]
	return mu_law(make_loud(resample(np.concatenate(parts), voice.config.sample_rate)))


def write(sounds, made_with):
	lines = ["#pragma once", "#include <Arduino.h>", "", f"// Made by voice/phrases.py with {made_with}: 16 kHz mono mu-law", ""]
	for key, text in PHRASES.items():
		name = f"PHRASE_{key.upper()}"
		lines += [f'// Phrase: "{text}"', f"const uint8_t {name}_DATA[] PROGMEM = {{"]
		lines += ["\t" + ",".join(map(str, sounds[key][at:at + 32])) + "," for at in range(0, len(sounds[key]), 32)]
		lines += ["};", f"const size_t {name}_SIZE = sizeof({name}_DATA);", ""]
	lines += ["struct AudioPhrase", "{", "\tconst char *name;", "\tconst char *text;", "\tconst uint8_t *data;", "\tsize_t size;",
		"\t// Said even while the web app suppresses Luke's voice", "\tbool error;", "};", "", "const AudioPhrase AUDIO_PHRASES[] = {"]
	for key, text in PHRASES.items():
		quoted = text.replace('"', '\\"')
		name = f"PHRASE_{key.upper()}"
		lines.append(f'\t{{"{key}", "{quoted}", {name}_DATA, {name}_SIZE, {"true" if key in ERRORS else "false"}}},')
	HEADER.write_text("\n".join(lines + ["};", ""]), encoding="utf-8", newline="\r\n")
	print(HEADER.name, sum(map(len, sounds.values())) // SAMPLE_RATE, "seconds,", len(sounds), "phrases")


if __name__ == "__main__":
	voice = PiperVoice.load(HERE / f"{VOICE}.onnx")
	write({key: speak(voice, text) for key, text in PHRASES.items()}, f"the Piper voice {VOICE}")
