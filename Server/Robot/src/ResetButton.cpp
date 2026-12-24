#include "ResetButton.h"
#include "WebServer.h"
#include "constants.h"
#include "setup.h"
#include <nvs_flash.h>

static constexpr uint32_t ShortestPress = 50, RestartAfter = 3000, FactoryAfter = 5000, StuckAfter = 15000;

static bool isPressed()
{
	return digitalRead(Constants::Pins::RESET_BUTTON) == LOW;
}

static void restartRobot()
{
	Serial.println("Reset button: restart");
	luke.stop();
	for (const uint32_t started = millis(); luke.moving() && millis() - started < 3000;) delay(20);
	luke.prepareRestart();
	ESP.restart();
}

static void watchButton(void *)
{
	// Still held means stuck, for example by a serial program. It counts again after it was released.
	bool done = isPressed();
	uint32_t since = millis();
	for (;; delay(20))
	{
		const uint32_t held = millis() - since;
		if (!isPressed())
		{
			if (!done && held >= ShortestPress) webServer.resetByButton();
			done = false;
			since = millis();
		}
		else if (!done && held >= RestartAfter)
			restartRobot();
	}
}

static void deleteSettings()
{
	Serial.println("Reset button: all settings are deleted");
	nvs_flash_deinit();
	const esp_err_t result = nvs_flash_erase();
	if (result != ESP_OK) Serial.printf("Reset button: %s\n", esp_err_to_name(result));
	ESP.restart();
}

// Blue: the restart is done. Purple: letting go now deletes everything. A button that is never released does nothing.
static void checkFactoryReset()
{
	const uint32_t started = millis();
	if (isPressed()) luke.ledStrip(0, 0, 255);
	for (bool warned = false; isPressed(); delay(20))
	{
		const uint32_t held = millis() - started;
		if (held >= StuckAfter) return luke.ledStrip(255, 255, 0);
		if (held < FactoryAfter || warned) continue;
		warned = true;
		luke.ledStrip(255, 0, 255);
	}
	if (millis() - started >= FactoryAfter) deleteSettings();
}

void setupResetButton()
{
	pinMode(Constants::Pins::RESET_BUTTON, INPUT_PULLUP);
	delay(1);
	checkFactoryReset();
	if (xTaskCreate(watchButton, "resetButton", 4096, nullptr, 1, nullptr) != pdPASS)
		Serial.println("Failed to start the reset button task");
}
