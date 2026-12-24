#pragma once
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <AsyncJson.h>
#include "Connection.h"
#include "UpdatePage.h"
#include <Preferences.h>
#include <atomic>
#include "Vision.h"
#include "LED.h"

class WebServer
{
public:
	WebServer(AsyncWebServer &server);
	void initialize();
	void loop();

private:
	AsyncWebServer &server;
	Preferences preferences;
	UpdatePage updatePage;
	Connection *connection = nullptr;
	std::atomic<bool> resetRequested{false};
	void setupEndpoints();
	void setupDocumentationEndpoints();
	void setupToneEndpoints();
	void setupVoiceEndpoints();
	void addJsonHandler(const char *uri, ArJsonRequestHandlerFunction callback);
	void setupPairingEndpoints();
	void setupCalibrationEndpoints();
	void registerRobot(AsyncWebServerRequest *request, uint8_t *data, size_t length);
	void resetPairing(AsyncWebServerRequest *request);
	void pairRobot(AsyncWebServerRequest *request, const String &robotId);
	bool savePairing(const String &robotId);
	void getIntrinsics(AsyncWebServerRequest *request);
	void getExtrinsics(AsyncWebServerRequest *request);
	bool readColor(AsyncWebServerRequest *request, JsonObject object, int values[3], LEDMode &ledMode);
	bool readColorMode(AsyncWebServerRequest *request, JsonVariant value, LEDMode &ledMode);
	void handleColor(AsyncWebServerRequest *request, JsonVariant &json);
	void setIntrinsics(AsyncWebServerRequest *request, JsonVariant &json);
	void setExtrinsics(AsyncWebServerRequest *request, JsonVariant &json);
	void saveIntrinsics();
	void saveExtrinsics();
};
