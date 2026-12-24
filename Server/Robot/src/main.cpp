#include "debug.h"
#include "setup.h"
#include "ResetButton.h"
#include "constants.h"
#include "WebServer.h"
#include <Arduino.h>
#include <ArduinoOTA.h>
#include <communication.h>
static void initializeRobotTask(void *)
{
	if (luke.begin())
		Serial.printf(
			"Servo motors: %u, DC motor: %u\n", luke.getDetectedMotorCount(), luke.dcMotorInitialized());
	else
		Serial.println(luke.lastError);
	vTaskDelete(nullptr);
}

void setup()
{
	setupSerial1();
	DebugPrint("setup: serial ready\n");
	luke.setupLEDS();
	DebugPrint("setup: leds\n");
	setupResetButton();
	setupWiFi();
	DebugPrint("setup: wifi done\n");
	setupWebServer();
	DebugPrint("setup: web server\n");
	setupOTA();
	ArduinoOTA.onStart([]() { luke.prepareRestart(); luke.stop(); });
	// This error means that the page /update is already busy with another one.
	ArduinoOTA.onError([](ota_error_t error) { if (error != OTA_BEGIN_ERROR) luke.updateEnded(); });
	DebugPrint("setup: ota\n");
	requestVisionSearch();
	DebugPrint("setup: vision search started\n");
	if (xTaskCreate(initializeRobotTask, "robotStartup", 8192, nullptr, 1, nullptr) != pdPASS)
	{
		snprintf(
			luke.lastError, sizeof(luke.lastError), "%s", "Failed to start robot initialization task");
		luke.ledStrip(255, 0, 0, lukeRobot::LEDMode::BLINK);
		Serial.println(luke.lastError);
	}
}

void loop()
{
	releaseSetupSerial();
#if DEBUG
	readSerialMonitor();
#endif
	webServer.loop();
	luke.updateLEDs();
	if (!luke.moving()) ArduinoOTA.handle();
	delay(1);
}
