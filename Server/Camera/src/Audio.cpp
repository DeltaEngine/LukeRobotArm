#include "Audio.h"
#include "debug.h"

Speaker speaker;

// Luke's own phrases and tones wait this long after the web app's audio, so they don't cut into its sentences
static const uint32_t STREAM_GAP_MS = 500;
// The web app repeats POST /voice {"suppress": true} while in voice mode; if it stops (closed, crashed), Luke talks
// and listens again after this
static const uint32_t SUPPRESS_MS = 60000;

Speaker::Speaker()
  : _txChan(NULL),
    _rxChan(NULL),
    _lastOutputMs(0),
    _soundQueue(NULL),
    audioRingBuffer(NULL),
    _i2sMutex(NULL)
{
}

bool Speaker::begin()
{
	// Room for two IP addresses read digit by digit (RobotCommands::sayIpAddresses)
	_soundQueue = xQueueCreate(48, sizeof(SoundCommand));
  _i2sMutex = xSemaphoreCreateMutex();
  audioRingBuffer = xRingbufferCreateWithCaps(256 * 1024, RINGBUF_TYPE_BYTEBUF, MALLOC_CAP_SPIRAM);
	if (!audioRingBuffer)
	{
		audioRingBuffer = xRingbufferCreate(128 * 1024, RINGBUF_TYPE_BYTEBUF);
	}
	if (!_soundQueue || !_i2sMutex || !audioRingBuffer)
  {
    DebugPrint("[FAIL] Failed to allocate FreeRTOS audio primitives.\n");
    return false;
  }
	pinMode(PA_ENABLE_PIN, OUTPUT);
  digitalWrite(PA_ENABLE_PIN, LOW);
  Wire.begin(CAMERA_SDA_PIN, CAMERA_SCL_PIN, 100000);
  Wire.beginTransmission(ES8311_I2C_ADDR);
  if (Wire.endTransmission() != 0)
	{
    DebugPrint("[FAIL] ES8311 codec not found on 0x18.\n");
    Wire.end();
    return false;
  }
  auto write_reg = [](uint8_t reg, uint8_t val)
	{
    Wire.beginTransmission(ES8311_I2C_ADDR);
    Wire.write(reg);
    Wire.write(val);
    Wire.endTransmission();
  };
  write_reg(0x00, 0x1F);
  delay(20);
  write_reg(0x00, 0x00);
  write_reg(0x01, 0x3F);
  write_reg(0x02, 0x00);
  write_reg(0x03, 0x10);
  write_reg(0x04, 0x10);
  write_reg(0x05, 0x00);
  write_reg(0x06, 0x03);
  write_reg(0x07, 0x00);
  write_reg(0x08, 0xFF);
  write_reg(0x09, 0x0C);
  write_reg(0x0A, 0x0C);
  write_reg(0x0D, 0x01);
  write_reg(0x0E, 0x02);
  write_reg(0x10, 0x1F);
  write_reg(0x11, 0x7F);
  write_reg(0x12, 0x00);
  write_reg(0x31, 0x00);
  write_reg(0x32, 0xD0);
  write_reg(0x37, 0x08);
  // Mic (ADC) as esp_codec_dev sets it up: analog MIC1 with 30 dB PGA, +30 dB digital scale, ADC volume 0 dB
  write_reg(0x14, 0x1A);
  write_reg(0x15, 0x40);
  write_reg(0x16, 0x05);
  write_reg(0x17, 0xBF);
  write_reg(0x1B, 0x0A);
  write_reg(0x1C, 0x6A);
  write_reg(0x00, 0x80);
  Wire.end();
  i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chan_cfg.dma_desc_num = 6;
  chan_cfg.dma_frame_num = 256;
  chan_cfg.auto_clear = true;
  if (i2s_new_channel(&chan_cfg, &_txChan, &_rxChan) != ESP_OK)
  {
    DebugPrint("[FAIL] Failed to allocate I2S channel.\n");
    return false;
  }
  i2s_std_config_t std_cfg = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_SAMPLE_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
      .mclk = (gpio_num_t)I2S_MCLK_PIN,
      .bclk = (gpio_num_t)I2S_BCLK_PIN,
      .ws   = (gpio_num_t)I2S_WS_PIN,
      .dout = (gpio_num_t)I2S_DOUT_PIN,
      .din  = (gpio_num_t)I2S_DIN_PIN,
      .invert_flags = {
        .mclk_inv = false,
        .bclk_inv = false,
        .ws_inv   = false,
      },
    },
  };
  std_cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  if (i2s_channel_init_std_mode(_txChan, &std_cfg) != ESP_OK ||
      i2s_channel_init_std_mode(_rxChan, &std_cfg) != ESP_OK ||
      i2s_channel_enable(_txChan) != ESP_OK || i2s_channel_enable(_rxChan) != ESP_OK)
  {
    DebugPrint("[FAIL] Failed to initialize/enable I2S speaker and mic.\n");
    return false;
  }
	xTaskCreatePinnedToCore(audioTask, "audioTask", 8192, this, 3, NULL, 1);
  digitalWrite(PA_ENABLE_PIN, HIGH);
  DebugPrint("[OK] Audio Subsystem Ready.\n");
  return true;
}

bool Speaker::writeStream(const uint8_t *data, size_t len, uint32_t timeout_ms)
{
  if (!audioRingBuffer || !data || len == 0) return false;
  return (xRingbufferSend(audioRingBuffer, data, len, pdMS_TO_TICKS(timeout_ms)) == pdTRUE);
}

// Blocks until count mono samples arrived; the mic is the left slot of the ES8311's stereo frames
size_t Speaker::readMic(int16_t *samples, size_t count)
{
  if (!_rxChan) return 0;
  int16_t stereo[256 * 2];
  size_t done = 0;
  while (done < count)
  {
    size_t frames = min((size_t)256, count - done);
    size_t bytes_read = 0;
    if (i2s_channel_read(_rxChan, stereo, frames * 2 * sizeof(int16_t), &bytes_read, portMAX_DELAY) != ESP_OK)
      break;
    for (size_t i = 0; i < bytes_read / (2 * sizeof(int16_t)); i++)
      samples[done++] = stereo[i * 2];
  }
  return done;
}

void Speaker::audioTask(void *param)
{
	Speaker *self = static_cast<Speaker *>(param);
  SoundCommand cmd;
  size_t bytes_read = 0;
  size_t bytes_written = 0;
  const size_t CHUNK_SAMPLES = 128;
  int16_t stereo_chunk[CHUNK_SAMPLES * 2];
  uint32_t lastStreamMs = 0;

  while (true)
  {
    // The web app's audio first, at most 4 KB (128 ms) at a time, so senders get space back while it plays
    uint8_t *raw_mono_pcm =
      (uint8_t *)xRingbufferReceiveUpTo(self->audioRingBuffer, &bytes_read, pdMS_TO_TICKS(15), 4096);
    if (raw_mono_pcm == NULL)
    {
      if (millis() - lastStreamMs < STREAM_GAP_MS || xQueueReceive(self->_soundQueue, &cmd, 0) != pdTRUE)
        continue;
      if (xSemaphoreTake(self->_i2sMutex, portMAX_DELAY) == pdTRUE)
      {
        digitalWrite(PA_ENABLE_PIN, HIGH);
        if (cmd.phrase)
          self->playPhraseSync(cmd);
        else
        {
          self->playToneSync(cmd.freq, cmd.duration_ms);
          if (uxQueueMessagesWaiting(self->_soundQueue) == 0)
          {
            vTaskDelay(pdMS_TO_TICKS(30));
          }
        }
        xSemaphoreGive(self->_i2sMutex);
      }
    }
    else
    {
      if (xSemaphoreTake(self->_i2sMutex, portMAX_DELAY) == pdTRUE)
      {
        digitalWrite(PA_ENABLE_PIN, HIGH);
        int16_t *mono_samples = (int16_t *)raw_mono_pcm;
        size_t total_samples = bytes_read / sizeof(int16_t);
        size_t samples_sent = 0;
        while (samples_sent < total_samples)
        {
          size_t count = min(CHUNK_SAMPLES, total_samples - samples_sent);
          for (size_t i = 0; i < count; i++)
          {
            int16_t s = mono_samples[samples_sent + i];
            stereo_chunk[i * 2]     = s;
            stereo_chunk[i * 2 + 1] = s;
          }
          i2s_channel_write(self->_txChan, stereo_chunk, count * 2 * sizeof(int16_t), &bytes_written, portMAX_DELAY);
          self->_lastOutputMs = millis();
          samples_sent += count;
        }
        vRingbufferReturnItem(self->audioRingBuffer, (void *)raw_mono_pcm);
        xSemaphoreGive(self->_i2sMutex);
      }
      lastStreamMs = millis();
    }
  }
}

void Speaker::playToneSync(float freqHz, uint32_t durationMs)
{
  if (!_txChan) return;
  size_t totalSamples = (AUDIO_SAMPLE_RATE * durationMs) / 1000;
  const size_t chunkSize = 128;
  int16_t buffer[chunkSize * 2];
  float phase = 0;
  float phaseInc = (2.0f * PI * freqHz) / AUDIO_SAMPLE_RATE;
  size_t samplesPlayed = 0;
  while (samplesPlayed < totalSamples)
  {
    size_t count = min((size_t)chunkSize, totalSamples - samplesPlayed);
    for (size_t i = 0; i < count; i++)
    {
      int16_t sample = (freqHz > 0.0f) ? (int16_t)(sin(phase) * 10000.0f) : 0;
      buffer[i * 2]     = sample;
      buffer[i * 2 + 1] = sample;
      phase += phaseInc;
      if (phase >= 2.0f * PI) phase -= 2.0f * PI;
    }
    size_t bytes_written = 0;
    i2s_channel_write(_txChan, buffer, count * 2 * sizeof(int16_t), &bytes_written, portMAX_DELAY);
    _lastOutputMs = millis();
    samplesPlayed += count;
  }
}

void Speaker::playBuffer(const uint8_t *pcm_data, size_t pcm_size)
{
  if (!audioRingBuffer || !pcm_data || pcm_size == 0) return;
  size_t offset = (pcm_size > 44 && memcmp(pcm_data, "RIFF", 4) == 0) ? 44 : 0;
  const uint8_t *data = pcm_data + offset;
  size_t length = pcm_size - offset;
  size_t sent = 0;
  while (sent < length)
  {
    size_t chunk = min((size_t)1024, length - sent);
    if (xRingbufferSend(audioRingBuffer, data + sent, chunk, pdMS_TO_TICKS(100)) != pdTRUE)
    {
      break;
    }
    sent += chunk;
  }
}

void Speaker::queueTone(float freq, uint32_t duration_ms)
{
  if (!_soundQueue) return;
  SoundCommand cmd = { nullptr, freq, duration_ms, false };
  xQueueSend(_soundQueue, &cmd, 0);
}

void Speaker::queueChime()
{
  queueTone(523.25f, 120);
  queueTone(659.25f, 120);
  queueTone(783.99f, 120);
  queueTone(1046.50f, 250);
  queueTone(0.0f, 100);
}

static int16_t muLawToPcm(uint8_t value)
{
  value = ~value;
  int magnitude = (((value & 0x0F) << 3) + 0x84) << ((value & 0x70) >> 4);
  return (value & 0x80) ? 0x84 - magnitude : magnitude - 0x84;
}

// Phrases are 8-bit G.711 mu-law (voice/phrases.py), half the flash of 16-bit PCM. Stops early when the web app suppresses
// Luke's voice meanwhile, unless the phrase plays anyway.
void Speaker::playPhraseSync(const SoundCommand &command)
{
  const AudioPhrase &phrase = *command.phrase;
  if (!command.evenIfSuppressed && suppressed()) return;
  _speaking = &phrase;
  _lastSpoken = &phrase;
  _spokenCount = _spokenCount + 1;
  const size_t CHUNK_SAMPLES = 128;
  int16_t stereo[CHUNK_SAMPLES * 2];
  for (size_t sent = 0; sent < phrase.size && (command.evenIfSuppressed || !suppressed()); sent += CHUNK_SAMPLES)
  {
    size_t count = min(CHUNK_SAMPLES, phrase.size - sent);
    for (size_t i = 0; i < count; i++)
      stereo[i * 2] = stereo[i * 2 + 1] = muLawToPcm(phrase.data[sent + i]);
    size_t bytes_written = 0;
    i2s_channel_write(_txChan, stereo, count * 2 * sizeof(int16_t), &bytes_written, portMAX_DELAY);
    _lastOutputMs = millis();
  }
  _speaking = nullptr;
}

bool Speaker::speakPhrase(const String& phrase, bool requested)
{
  for (const AudioPhrase &entry : AUDIO_PHRASES)
    if (phrase == entry.name)
    {
      SoundCommand cmd = { &entry, 0, 0, requested || entry.error };
      if (!cmd.evenIfSuppressed && suppressed())
        DebugPrint("[Audio] Not saying %s, the web app is talking\n", entry.name);
      else if (!_soundQueue || xQueueSend(_soundQueue, &cmd, 0) != pdTRUE)
        DebugPrint("[Audio] Too much to say, %s dropped\n", entry.name);
      return true;
    }
  DebugPrint("[Audio] Unknown phrase: %s\n", phrase.c_str());
  return false;
}

void Speaker::suppress(bool on)
{
  _suppressedUntilMs = millis() + SUPPRESS_MS;
  _suppressing = on;
}

bool Speaker::suppressed() const
{
  return _suppressing && (int32_t)(_suppressedUntilMs - millis()) > 0;
}

uint32_t Speaker::suppressedMsLeft() const
{
  return suppressed() ? _suppressedUntilMs - millis() : 0;
}