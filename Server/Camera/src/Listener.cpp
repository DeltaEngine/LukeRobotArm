#include "Listener.h"
#include <atomic>
#include "Audio.h"
#include "RobotCommands.h"
#include "debug.h"
#include "esp_afe_sr_models.h"
#include "esp_mn_models.h"
#include "esp_mn_iface.h"
#include "esp_mn_speech_commands.h"
#include "model_path.h"
#include "esp_partition.h"

Listener listener;

// Ignore the mic while Luke talks and shortly after, so he doesn't react to himself
static const uint32_t ECHO_TAIL_MS = 500;
// Longest MultiNet detection window, a new one starts whenever speech begins
static const int COMMAND_TIMEOUT_MS = 6000;

// MultiNet7 turns these into phonemes on the board: lowercase English, numbers spelled out, no punctuation, letters
// as single words ("i p"). Several phrases can mean the same command. A phrase that is the start of a longer one
// with a different command ("store position" / "store position one") would trigger before the longer one ends, so
// those use other words; only Greeting waits for the end of the speech instead (detectSpeech). While Luke isn't
// listening only the Wake and Greeting phrases are active, then all others but SLEEPING_ONLY: "luke" so "luke stop"
// isn't taken for "luke", "hi luke" so "bye luke" isn't heard as it.
static const char *SLEEPING_ONLY[] = {"luke", "hi luke"};
static const struct
{
	VoiceCommand command;
	const char *phrase;
} phrases[] = {
	{VoiceCommand::Wake, "luke"},
	{VoiceCommand::Wake, "hi luke"},
	{VoiceCommand::Wake, "hello luke"},
	{VoiceCommand::Wake, "hey luke"},
	{VoiceCommand::Wake, "lets go luke"},
	{VoiceCommand::Wake, "luke are you up"},
	{VoiceCommand::Wake, "wake up luke"},
	{VoiceCommand::Wake, "good morning luke"},
	{VoiceCommand::Wake, "how is it going luke"},
	{VoiceCommand::Wake, "hows it going luke"},
	{VoiceCommand::Greeting, "hi"},
	{VoiceCommand::Greeting, "hello"},
	{VoiceCommand::Greeting, "hey"},
	{VoiceCommand::Greeting, "good morning"},
	{VoiceCommand::Greeting, "how are you"},
	{VoiceCommand::Greeting, "how are you doing"},
	{VoiceCommand::Goodbye, "goodbye"},
	{VoiceCommand::Goodbye, "goodbye luke"},
	{VoiceCommand::Goodbye, "bye luke"},
	{VoiceCommand::Goodbye, "bye bye"},
	{VoiceCommand::Goodbye, "bye bye luke"},
	{VoiceCommand::Goodbye, "see ya"},
	{VoiceCommand::Goodbye, "see ya luke"},
	{VoiceCommand::Goodbye, "see you"},
	{VoiceCommand::Goodbye, "see you luke"},
	{VoiceCommand::Goodbye, "see you later"},
	{VoiceCommand::Goodbye, "see you later luke"},
	{VoiceCommand::Goodbye, "good night"},
	{VoiceCommand::Goodbye, "good night luke"},
	{VoiceCommand::Goodbye, "thats all"},
	{VoiceCommand::Goodbye, "that is all"},
	{VoiceCommand::Commands, "commands"},
	{VoiceCommand::Commands, "list commands"},
	{VoiceCommand::Commands, "what can you do"},
	{VoiceCommand::Commands, "help"},
	{VoiceCommand::HowAreYou, "how are you"},
	{VoiceCommand::HowAreYou, "how are you doing"},
	{VoiceCommand::Name, "what is your name"},
	{VoiceCommand::Name, "who are you"},
	{VoiceCommand::Thanks, "thank you"},
	{VoiceCommand::Thanks, "thanks luke"},
	{VoiceCommand::IpAddress, "what is your i p address"},
	{VoiceCommand::IpAddress, "what is your i p"},
	{VoiceCommand::IpAddress, "whats your i p"},
	{VoiceCommand::IpAddress, "whats your i p address"},
	{VoiceCommand::IpAddress, "what is the robot i p"},
	{VoiceCommand::IpAddress, "what is the robot i p address"},
	{VoiceCommand::IpAddress, "whats the robot i p"},
	{VoiceCommand::IpAddress, "what is the camera i p"},
	{VoiceCommand::IpAddress, "what is the i p address"},
	{VoiceCommand::IpAddress, "whats the i p address"},
	{VoiceCommand::MoveUp, "move up"},
	{VoiceCommand::MoveUp, "go up"},
	{VoiceCommand::MoveDown, "move down"},
	{VoiceCommand::MoveDown, "go down"},
	{VoiceCommand::MoveLeft, "move left"},
	{VoiceCommand::MoveLeft, "go left"},
	{VoiceCommand::MoveRight, "move right"},
	{VoiceCommand::MoveRight, "go right"},
	{VoiceCommand::MoveForward, "move forward"},
	{VoiceCommand::MoveForward, "go forward"},
	{VoiceCommand::MoveBackward, "move backward"},
	{VoiceCommand::MoveBackward, "move back"},
	{VoiceCommand::MoveBackward, "go back"},
	{VoiceCommand::RotateLeft90, "rotate left ninety degrees"},
	{VoiceCommand::RotateLeft90, "turn left ninety degrees"},
	{VoiceCommand::RotateLeft90, "rotate ninety degrees left"},
	{VoiceCommand::RotateLeft45, "rotate left forty five degrees"},
	{VoiceCommand::RotateLeft45, "turn left forty five degrees"},
	{VoiceCommand::RotateLeft45, "rotate forty five degrees left"},
	{VoiceCommand::RotateLeft30, "rotate left thirty degrees"},
	{VoiceCommand::RotateLeft30, "turn left thirty degrees"},
	{VoiceCommand::RotateLeft30, "rotate thirty degrees left"},
	{VoiceCommand::RotateRight90, "rotate right ninety degrees"},
	{VoiceCommand::RotateRight90, "turn right ninety degrees"},
	{VoiceCommand::RotateRight90, "rotate ninety degrees right"},
	{VoiceCommand::RotateRight45, "rotate right forty five degrees"},
	{VoiceCommand::RotateRight45, "turn right forty five degrees"},
	{VoiceCommand::RotateRight45, "rotate forty five degrees right"},
	{VoiceCommand::RotateRight30, "rotate right thirty degrees"},
	{VoiceCommand::RotateRight30, "turn right thirty degrees"},
	{VoiceCommand::RotateRight30, "rotate thirty degrees right"},
	{VoiceCommand::Grab, "grab"},
	{VoiceCommand::Grab, "grab it"},
	{VoiceCommand::Grab, "close the gripper"},
	{VoiceCommand::Release, "release"},
	{VoiceCommand::Release, "let go"},
	{VoiceCommand::Release, "open the gripper"},
	// Also ends listening, like Goodbye
	{VoiceCommand::Stop, "stop"},
	{VoiceCommand::Stop, "stop moving"},
	{VoiceCommand::Stop, "stop it"},
	{VoiceCommand::Stop, "stop luke"},
	{VoiceCommand::Stop, "luke stop"},
	{VoiceCommand::Stop, "stop listening"},
	{VoiceCommand::StorePosition, "store position"},
	{VoiceCommand::StorePosition, "save position"},
	{VoiceCommand::RepeatMovement, "repeat movement"},
	{VoiceCommand::RepeatMovement, "repeat the movement"},
	{VoiceCommand::RepeatMovement, "do it again"},
	{VoiceCommand::ClearPositions, "clear positions"},
	{VoiceCommand::ClearPositions, "forget all positions"},
	{VoiceCommand::StorePosition1, "remember position one"},
	{VoiceCommand::StorePosition2, "remember position two"},
	{VoiceCommand::StorePosition3, "remember position three"},
	{VoiceCommand::MoveToPosition1, "move to position one"},
	{VoiceCommand::MoveToPosition1, "go to position one"},
	{VoiceCommand::MoveToPosition2, "move to position two"},
	{VoiceCommand::MoveToPosition2, "go to position two"},
	{VoiceCommand::MoveToPosition3, "move to position three"},
	{VoiceCommand::MoveToPosition3, "go to position three"},
	{VoiceCommand::RememberCup, "remember the cup"},
	{VoiceCommand::RememberCup, "this is the cup"},
	{VoiceCommand::RememberBall, "remember the ball"},
	{VoiceCommand::RememberBall, "this is the ball"},
	{VoiceCommand::RememberBox, "remember the box"},
	{VoiceCommand::RememberBox, "this is the box"},
	{VoiceCommand::RememberBin, "remember the bin"},
	{VoiceCommand::RememberBin, "this is the bin"},
	{VoiceCommand::MoveToCup, "move to the cup"},
	{VoiceCommand::MoveToCup, "go to the cup"},
	{VoiceCommand::MoveToBall, "move to the ball"},
	{VoiceCommand::MoveToBall, "go to the ball"},
	{VoiceCommand::MoveToBox, "move to the box"},
	{VoiceCommand::MoveToBox, "go to the box"},
	{VoiceCommand::MoveToBin, "move to the bin"},
	{VoiceCommand::MoveToBin, "go to the bin"},
};

// Speech MultiNet gets again after a greeting, so it still hears the start of what follows ("luke" of "hi luke")
static const uint32_t REPLAY_MS = 150;
// The greeting hint isn't repeated sooner, people in the room may greet each other
static const uint32_t GREETING_HINT_MS = 30000;

// Loudest raw mic sample since the detect task last reset it (data_volume isn't filled in with VADNet)
static volatile int micPeak;
// Between a wake and a goodbye or stop phrase
static std::atomic<bool> listening{false};
static srmodel_list_t *models;
static const esp_afe_sr_iface_t *afeHandle;
static esp_afe_sr_data_t *afeData;
static esp_mn_iface_t *multinet;
static model_iface_data_t *multinetData;
// Only used by the detect task: the last REPLAY_MS of speech, a greeting waiting for the end of the speech, and
// whether anything was recognized in it
static int chunkSize;
static int replayChunks;
static int16_t *recentSpeech;
static int recentCount;
static bool greeted;
static bool recognized;

static const char *phraseOf(int command)
{
	for (const auto &entry : phrases)
		if ((int)entry.command == command) return entry.phrase;
	return "?";
}

// Only the Wake and Greeting phrases while Luke sleeps, so nothing else can be misheard
static bool activeWhile(bool listening, VoiceCommand command, const char *phrase)
{
	if (!listening) return command == VoiceCommand::Wake || command == VoiceCommand::Greeting;
	if (command == VoiceCommand::Greeting) return false;
	for (const char *sleepingOnly : SLEEPING_ONLY)
		if (strcmp(phrase, sleepingOnly) == 0) return false;
	return true;
}

// Only call from the detect task
static void loadPhrases(bool listening)
{
	esp_mn_commands_clear();
	int count = 0;
	for (const auto &entry : phrases)
		if (activeWhile(listening, entry.command, entry.phrase))
		{
			if (esp_mn_commands_add((int)entry.command, entry.phrase) == ESP_OK)
				count++;
			else
				DebugPrint("Listener: phrase rejected \"%s\"\n", entry.phrase);
		}
	esp_mn_error_t *errors = esp_mn_commands_update();
	for (int i = 0; errors && i < errors->num; i++)
		DebugPrint("Listener: phrase not added \"%s\"\n", errors->phrases[i]->string);
	DebugPrint("Listener: %d phrases while %s\n", count, listening ? "listening" : "sleeping");
}

static bool micMuted()
{
	return millis() - speaker.lastOutputMs() < ECHO_TAIL_MS;
}

// esp_srmodel_init crashes on an erased partition; srmodels.bin starts with its model count
static bool modelPartitionFlashed()
{
	const esp_partition_t *partition =
		esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "model");
	uint32_t count = 0;
	return partition && esp_partition_read(partition, 0, &count, sizeof(count)) == ESP_OK && count > 0 &&
		count < 64;
}

bool Listener::begin()
{
	if (!modelPartitionFlashed())
	{
		DebugPrint("[FAIL] Listener: 'model' partition is empty, upload with pio to flash the speech models\n");
		return false;
	}
	models = esp_srmodel_init("model");
	if (!models || models->num == 0)
	{
		DebugPrint("[FAIL] Listener: no speech models in the 'model' partition, upload with pio to flash them\n");
		return false;
	}
	char *multinetName = esp_srmodel_filter(models, ESP_MN_PREFIX, ESP_MN_ENGLISH);
	if (!multinetName)
	{
		DebugPrint("[FAIL] Listener: no English MultiNet model in the 'model' partition\n");
		return false;
	}
	// One mic and no echo cancellation; AGC levels the quiet mic, VAD tells when someone talks
	afe_config_t *afeConfig = afe_config_init("M", models, AFE_TYPE_SR, AFE_MODE_HIGH_PERF);
	afeConfig->wakenet_init = false;
	afeConfig->aec_init = false;
	afeConfig->agc_init = true;
	afeConfig->agc_mode = AFE_AGC_MODE_WEBRTC;
	afeConfig->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
	afe_config_check(afeConfig);
	afeHandle = esp_afe_handle_from_config(afeConfig);
	afeData = afeHandle->create_from_config(afeConfig);
	afe_config_free(afeConfig);

	multinet = esp_mn_handle_from_name(multinetName);
	multinetData = multinet->create(multinetName, COMMAND_TIMEOUT_MS);
	esp_mn_commands_alloc(multinet, multinetData);
	loadPhrases(false);
	chunkSize = multinet->get_samp_chunksize(multinetData);
	if (chunkSize != afeHandle->get_fetch_chunksize(afeData))
	{
		DebugPrint("[FAIL] Listener: MultiNet and AFE chunk sizes differ\n");
		return false;
	}
	replayChunks = max(1, (int)(REPLAY_MS * AUDIO_SAMPLE_RATE / 1000 / chunkSize));
	recentSpeech = (int16_t *)heap_caps_malloc(replayChunks * chunkSize * sizeof(int16_t), MALLOC_CAP_SPIRAM);
	if (!recentSpeech)
	{
		DebugPrint("[FAIL] Listener: no memory for the speech replay\n");
		return false;
	}
	xTaskCreatePinnedToCore(feedTask, "micFeed", 4096, NULL, 5, NULL, 0);
	xTaskCreatePinnedToCore(detectTask, "listen", 8192, NULL, 4, NULL, 1);
	DebugPrint("[OK] Listener: %s, say \"hi luke\"\n", multinetName);
	return true;
}

void Listener::feedTask(void *param)
{
	int chunk = afeHandle->get_feed_chunksize(afeData) * afeHandle->get_feed_channel_num(afeData);
	int16_t *samples = (int16_t *)heap_caps_malloc(chunk * sizeof(int16_t), MALLOC_CAP_INTERNAL);
	while (true)
	{
		speaker.readMic(samples, chunk);
		if (micMuted())
			memset(samples, 0, chunk * sizeof(int16_t));
		else
			for (int i = 0; i < chunk; i++)
				if (abs(samples[i]) > micPeak) micPeak = abs(samples[i]);
		afeHandle->feed(afeData, samples);
	}
}

// Feeds MultiNet one chunk, true if it recognized a phrase (logged with its probability, MultiNet cleaned)
static bool detect(int16_t *samples, VoiceCommand &command)
{
	esp_mn_state_t state = multinet->detect(multinetData, samples);
	if (state == ESP_MN_STATE_TIMEOUT) multinet->clean(multinetData);
	if (state != ESP_MN_STATE_DETECTED) return false;
	esp_mn_results_t *mnResult = multinet->get_results(multinetData);
	command = (VoiceCommand)mnResult->command_id[0];
	DebugPrint("Heard \"%s\" (probability %.2f)\n", mnResult->string[0] ? mnResult->string : phraseOf((int)command),
		mnResult->prob[0]);
	for (int i = 1; i < mnResult->num; i++)
		DebugPrint("  or \"%s\" (%.2f)\n", phraseOf(mnResult->command_id[i]), mnResult->prob[i]);
	multinet->clean(multinetData);
	recognized = true;
	return true;
}

// One chunk of speech. A greeting fires before a wake phrase it starts is finished ("hi" of "hi luke"), so it only
// counts when the speech ends without another phrase (detectTask); meanwhile the cleaned MultiNet gets the last
// REPLAY_MS again to hear the rest ("luke").
void Listener::detectSpeech(int16_t *samples)
{
	int16_t *kept = recentSpeech + (recentCount++ % replayChunks) * chunkSize;
	memcpy(kept, samples, chunkSize * sizeof(int16_t));
	VoiceCommand command;
	if (!detect(kept, command)) return;
	if (command == VoiceCommand::Greeting)
	{
		if (greeted) return;
		greeted = true;
		DebugPrint("  a greeting, unless a wake phrase follows\n");
		for (int i = max(0, recentCount - replayChunks); i < recentCount; i++)
			if (detect(recentSpeech + (i % replayChunks) * chunkSize, command)) break;
		if (command == VoiceCommand::Greeting) return;
	}
	greeted = false;
	listener.handle(command);
}

// MultiNet only runs on speech: a fresh detection window starts when the VAD hears a voice, beginning with the
// audio the VAD buffered before it triggered, and ends when the VAD reports silence again. Every stretch of
// speech is logged with its loudness, and every recognized phrase with its probability. While the web app is in
// voice mode (speaker.suppressed) Luke doesn't listen, and he has to be woken up again after it.
void Listener::detectTask(void *param)
{
	bool wasMuted = false;
	bool wasSuppressed = false;
	bool inSpeech = false;
	uint32_t speechStartMs = 0;
	bool phrasesListening = false;
	while (true)
	{
		afe_fetch_result_t *result = afeHandle->fetch(afeData);
		if (!result || result->ret_value == ESP_FAIL) continue;
		bool suppressed = speaker.suppressed();
		if (suppressed != wasSuppressed)
		{
			wasSuppressed = suppressed;
			if (suppressed) listening = false;
			DebugPrint(suppressed ? "Listener: the web app talks to the user, not listening\n"
				: "Listener: the web app stopped talking, say \"hi luke\"\n");
		}
		// handle() woke Luke up or sent him to sleep
		if (listening != phrasesListening)
		{
			phrasesListening = listening;
			loadPhrases(phrasesListening);
			multinet->clean(multinetData);
		}
		if (micMuted() || suppressed)
		{
			wasMuted = true;
			continue;
		}
		if (wasMuted)
		{
			multinet->clean(multinetData);
			wasMuted = false;
			inSpeech = false;
			greeted = false;
		}
		if (result->vad_state == VAD_SPEECH)
		{
			if (!inSpeech)
			{
				inSpeech = true;
				recognized = false;
				greeted = false;
				recentCount = 0;
				speechStartMs = millis();
				micPeak = 0;
				multinet->clean(multinetData);
				int cached = result->vad_cache_size / sizeof(int16_t);
				for (int offset = 0; offset + chunkSize <= cached; offset += chunkSize)
					detectSpeech(result->vad_cache + offset);
			}
			detectSpeech(result->data);
		}
		else if (inSpeech)
		{
			// For comparison: Luke's own speaker, right next to the mic, peaks around -28 dBFS
			inSpeech = false;
			DebugPrint("Heard speech: %.1f s, mic peak %.0f dBFS%s\n", (millis() - speechStartMs) / 1000.0f,
				20 * log10f(max((int)micPeak, 1) / 32768.0f), recognized ? "" : ", no known phrase");
			if (greeted) listener.handle(VoiceCommand::Greeting);
			greeted = false;
		}
	}
}

bool Listener::isListening() const
{
	return listening;
}

// Until a wake phrase nothing else counts but a greeting, then everything until a goodbye or stop phrase
void Listener::handle(VoiceCommand command)
{
	static uint32_t lastHintMs = 0;
	if (command == VoiceCommand::Greeting)
	{
		if (lastHintMs && millis() - lastHintMs < GREETING_HINT_MS)
		{
			DebugPrint("  no hint, Luke gave one less than %d s ago\n", (int)(GREETING_HINT_MS / 1000));
			return;
		}
		lastHintMs = millis();
	}
	else if (!listening && command != VoiceCommand::Wake)
	{
		DebugPrint("  ignored, not listening (say \"hi luke\")\n");
		return;
	}
	if (command == VoiceCommand::Wake)
	{
		if (listening)
			command = VoiceCommand::StillListening;
		else
			DebugPrint("Listener: listening until \"bye luke\" or \"stop\"\n");
		listening = true;
	}
	else if (command == VoiceCommand::Goodbye || command == VoiceCommand::Stop)
	{
		DebugPrint("Listener: stopped listening\n");
		listening = false;
	}
	robotCommands.handle(command);
}
