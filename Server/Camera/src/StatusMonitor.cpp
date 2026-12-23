#include "StatusMonitor.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include "Audio.h"
#include "WifiConnection.h"
#include "debug.h"

StatusMonitor statusMonitor;

// Also the time the robot gets to boot before the first check
static const uint32_t CHECK_INTERVAL_MS = 20000;
// Answers 204 without content, what phones use to tell whether a network reaches the internet
static const char *INTERNET_CHECK_URL = "http://connectivitycheck.gstatic.com/generate_204";

// Said once it showed up in two checks in a row (one lost request isn't a problem yet), again after it went away
class Problem
{
public:
	Problem(const char *phrase, const char *description) : phrase(phrase), description(description) {}

	void update(bool present)
	{
		if (!present)
		{
			if (seen >= 2) DebugPrint("Status: fixed, %s\n", description);
			seen = 0;
		}
		else if (seen < 2 && ++seen == 2)
		{
			DebugPrint("Status: %s\n", description);
			speaker.speakPhrase(phrase);
		}
	}

private:
	const char *phrase;
	const char *description;
	int seen = 0;
};

static Problem noInternet("no_internet", "no internet");
static Problem robotUnreachable("robot_unreachable", "robot controller not answering");
static Problem motorsMissing("motors_not_connected", "no servo motors detected");
static Problem motorNotResponding("motor_not_responding", "a servo motor is not responding");

static bool internetReachable()
{
	HTTPClient http;
	http.begin(INTERNET_CHECK_URL);
	http.setTimeout(3000);
	int code = http.GET();
	http.end();
	return code == 204;
}

// The robot's GET /status, looking for the robot first if it wasn't found at boot; false if it doesn't answer
static bool readRobotStatus(JsonDocument &status)
{
	if (wifi.robotIP == IPAddress(0, 0, 0, 0)) wifi.findRobotViaMDNS();
	if (wifi.robotIP == IPAddress(0, 0, 0, 0)) return false;
	HTTPClient http;
	http.begin("http://" + wifi.robotIP.toString() + "/status");
	http.setTimeout(2000);
	int code = http.GET();
	bool answered = code == 200 && !deserializeJson(status, http.getString());
	http.end();
	if (!answered) DebugPrint("Status: robot GET /status -> HTTP %d\n", code);
	return answered;
}

void StatusMonitor::begin()
{
	xTaskCreatePinnedToCore(task, "status", 8192, nullptr, 1, nullptr, 0);
}

void StatusMonitor::task(void *param)
{
	while (true)
	{
		vTaskDelay(pdMS_TO_TICKS(CHECK_INTERVAL_MS));
		if (WiFi.status() != WL_CONNECTED) continue;
		noInternet.update(!internetReachable());
		JsonDocument status;
		bool answered = readRobotStatus(status);
		robotUnreachable.update(!answered);
		if (!answered) continue;
		int motors = status["servo_motors"] | -1;
		bool notResponding = false;
		for (JsonVariant error : status["errors"].as<JsonArray>())
			if (strstr(error | "", "not responding")) notResponding = true;
		motorsMissing.update(motors == 0);
		motorNotResponding.update(motors != 0 && notResponding);
	}
}
