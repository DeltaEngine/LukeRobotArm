#pragma once

#include <Wire.h>
#include "driver/i2s_std.h"
#include <math.h>
#include "Constants.h"
#include <Arduino.h>
#include "audio_phrases.h"
#include "freertos/ringbuf.h"

struct SoundCommand {
	// A flash phrase, or a tone of freq and duration_ms when nullptr
	const AudioPhrase *phrase;
	float freq;
	uint32_t duration_ms;
	// Played even while the web app suppresses Luke's voice: errors and phrases the web app asked for
	bool evenIfSuppressed;
};

// The ES8311 speaker and mic. The web app's audio (/play_audio, audioRingBuffer) plays first, Luke's own phrases
// and tones wait in a queue until it paused.
class Speaker
{
	public:
	Speaker();
	RingbufHandle_t audioRingBuffer;
	bool begin();
	void queueChime();
	// Queues a phrase of audio_phrases.h, false if there is none of that name. While suppressed only errors play,
	// or any phrase when requested by the web app (GET /speak).
	bool speakPhrase(const String& phrase, bool requested = false);
	void queueTone(float freq, uint32_t duration_ms);
  void playBuffer(const uint8_t *pcm_data, size_t pcm_size);
	bool writeStream(const uint8_t *data, size_t len, uint32_t timeout_ms = 100);
	size_t readMic(int16_t *samples, size_t count);
	// millis() of the last sound sent to the speaker, the Listener ignores the mic shortly after it
	uint32_t lastOutputMs() const { return _lastOutputMs; }
	// For GET /voice: the phrase playing now (nullptr while quiet), the one before and how many started since boot
	const AudioPhrase *speaking() const { return _speaking; }
	const AudioPhrase *lastSpoken() const { return _lastSpoken; }
	uint32_t spokenCount() const { return _spokenCount; }
	// The web app is in voice mode and talks to the user itself (POST /voice): Luke's own phrases stay quiet except
	// errors, and the Listener doesn't listen. Ends with suppress(false) or SUPPRESS_MS after the last suppress(true).
	void suppress(bool on);
	bool suppressed() const;
	uint32_t suppressedMsLeft() const;

	private:
	i2s_chan_handle_t _txChan;
	i2s_chan_handle_t _rxChan;
	volatile uint32_t _lastOutputMs;
	QueueHandle_t _soundQueue;
	SemaphoreHandle_t _i2sMutex;
	const AudioPhrase *volatile _speaking = nullptr;
	const AudioPhrase *volatile _lastSpoken = nullptr;
	volatile uint32_t _spokenCount = 0;
	volatile bool _suppressing = false;
	volatile uint32_t _suppressedUntilMs = 0;
	bool initCodec();
  bool initI2S();
  void playToneSync(float freqHz, uint32_t durationMs);
	void playPhraseSync(const SoundCommand &command);
	static void audioTask(void *param);
};
extern Speaker speaker;
