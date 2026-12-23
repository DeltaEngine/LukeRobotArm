#include <Arduino.h>
#include <audio_phrases.h>
#include "WifiConnection.h"
#include "WebServer.h"
#include "Constants.h"
#include "Vision.h"
#include "Audio.h"
#include "Listener.h"
#include "RobotCommands.h"
#include "StatusMonitor.h"
#include "debug.h"
#include "LED.h"

static bool resetButtonHeld()
{
	uint32_t pressStart = millis();
	while (digitalRead(RESET_BUTTON_PIN) == LOW)
	{
		if (millis() - pressStart >= 5000) return true;
		delay(100);
	}
	return false;
}

static void checkFactoryResetButton()
{
	pinMode(RESET_BUTTON_PIN, INPUT_PULLUP);
	if (!resetButtonHeld()) return;
	Preferences prefs;
	prefs.begin("pairing", false);
	prefs.clear();
	prefs.end();
	setPixels(0, 255, 0);
	delay(1000);
	ESP.restart();
}

// Luke introduces himself on his very first start, and again after a factory reset (it clears "pairing")
static void welcomeOnFirstBoot()
{
	Preferences prefs;
	prefs.begin("pairing", false);
	if (!prefs.getBool("welcomed", false))
	{
		speaker.speakPhrase("first_boot");
		prefs.putBool("welcomed", true);
	}
	prefs.end();
}

void setup()
{
  Serial.begin(115200);
  delay(1500);
  DebugPrint("--- Initializing ESP32-P4 Vision & Audio Node ---");
  speaker.begin();
	setupLED();
	welcomeOnFirstBoot();
	// Before the Wi-Fi, which waits until it is set up: Luke can still say that it isn't ("what is your ip address")
	robotCommands.begin();
	listener.begin();
	wifi.init();
  speaker.speakPhrase("luke_ready");
  speaker.queueChime();
	loadCameraParameters();
	webServer.initialize();
	setupCamera();
	DebugPrint("Stream: http://%s:81/\n", WiFi.localIP().toString().c_str());
	statusMonitor.begin();
	//speaker.speakPhrase("hello");
  setPixels(255, 255, 255);
}

void loop()
{
	if (WiFi.status() != WL_CONNECTED)
	{
		// The restart reconnects, or waits for the Wi-Fi from Luke; say why it goes quiet first
		speaker.speakPhrase("wifi_disconnected");
		delay(2000);
		ESP.restart();
	}
	webServer.loop();
	updateLEDs();
}