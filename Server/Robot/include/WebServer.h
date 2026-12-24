#pragma once
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <AsyncJson.h>
#include "Connection.h"
#include "UpdatePage.h"
#include "Luke.h"
enum class VisionStatus : uint8_t;

class WebServer
{
public:
	WebServer(lukeRobot::Luke &luke, AsyncWebServer &server);
	void initialize();
	void loop();
	void resetByButton();
	void addJsonHandler(const char *uri, ArJsonRequestHandlerFunction callback);

private:
	AsyncWebServer &server;
	lukeRobot::Luke &luke;
	UpdatePage updatePage;
	Connection *connection = nullptr;
	void setupEndpoints();
	bool refuseWhileMoving(AsyncWebServerRequest *request);
	void sendParameters(AsyncWebServerRequest *request);
	void handleParameters(AsyncWebServerRequest *request, JsonVariant &json);
	void setupDocumentationEndpoints();
	void statusErrors(JsonArray errors, VisionStatus visionState);
	void sendIdentity(AsyncWebServerRequest *request);
	void sendStatus(AsyncWebServerRequest *request);
	void handleMove(AsyncWebServerRequest *request, JsonVariant &json);
	bool readColor(
		AsyncWebServerRequest *request, JsonObject object, int values[3], lukeRobot::LEDMode &ledMode);
	void handleColor(AsyncWebServerRequest *request, JsonVariant &json);
	bool readColorMode(
		AsyncWebServerRequest *request, JsonVariant value, lukeRobot::LEDMode &ledMode);
	const char *getOpenApiJSON();
	const char *getSwaggerUi();
};
