#include "WebServer.h"
#include "PicturePage.h"
#include "OwnNames.h"
#include "OpenApi.h"
#include <cmath>
#include <cstring>
#include <initializer_list>
#include "Vision.h"
#include "WifiConnection.h"
#include "LED.h"
#include "Audio.h"
#include "Listener.h"

static void sendJson(AsyncWebServerRequest *request, const JsonDocument &document, int code = 200)
{
	String response;
	serializeJson(document, response);
	request->send(code, "application/json", response);
}

static void sendMessage(AsyncWebServerRequest *request, int code, const String &message)
{
	JsonDocument document;
	document[code == 200 ? "message" : "error"] = message;
	sendJson(request, document, code);
}

static bool checkFields(
	AsyncWebServerRequest *request, JsonObject object, std::initializer_list<const char *> names)
{
	if (object.isNull())
	{
		sendMessage(request, 400, "Expected a JSON object");
		return false;
	}
	for (JsonPair field : object)
	{
		bool known = false;
		for (const char *name : names)
			if (strcmp(name, field.key().c_str()) == 0) known = true;
		if (!known)
		{
			sendMessage(request, 400, String("Unsupported field: ") + field.key().c_str());
			return false;
		}
	}
	return true;
}

static bool numberInRange(JsonVariant value, float minimum, float maximum)
{
	return value.is<float>() && std::isfinite(value.as<float>()) && value.as<float>() >= minimum &&
				 value.as<float>() <= maximum;
}

WebServer::WebServer(AsyncWebServer &server) : server(server) {}

// The robot pairs without a token. It is no web page, and its call has a body: without one /register clears everything.
static bool needsToken(AsyncWebServerRequest *request)
{
	if (request->url() == "/register") return !request->contentLength() || request->hasHeader("Origin");
	return request->method() != AsyncWebRequestMethod::HTTP_GET || request->url() == "/speak";
}

void WebServer::initialize()
{
	server.addHandler(new OwnNames({WiFi.getHostname()}));
	connection = new Connection(server, {needsToken, [this]() { return updatePage.running(); }, nullptr});
	server.addHandler(connection);
	updatePage.begin(server);
	server.on("/picture", AsyncWebRequestMethod::HTTP_GET, [](AsyncWebServerRequest *request) { request->send(200, "text/html", picturePage); });
	setupEndpoints();
	server.begin();
}

static void handleMissingEndpoint(AsyncWebServerRequest *request)
{
	if (request->method() == AsyncWebRequestMethod::HTTP_POST)
		for (const char *uri : {"/color", "/intrinsics", "/extrinsics", "/voice"})
			if (request->url() == uri)
			{
				sendMessage(
					request, 400, "Content-Type must be application/json; see request example in /swagger");
				return;
			}
	sendMessage(request, 404, "Endpoint not found; see /swagger");
}

void WebServer::setupEndpoints()
{
	setupPairingEndpoints();
	setupCalibrationEndpoints();
	setupDocumentationEndpoints();
	setupToneEndpoints();
	setupVoiceEndpoints();
	//server.on("/status", AsyncWebRequestMethod::HTTP_GET, [](AsyncWebServerRequest *request){ request->send(200, "application/json", cameraStatus()); });
	server.onNotFound(handleMissingEndpoint);
}

void WebServer::setupPairingEndpoints()
{
	server.on(
		"/register", AsyncWebRequestMethod::HTTP_POST,
		[this](AsyncWebServerRequest *request)
		{
			if (!request->getResponse()) resetPairing(request);
		},
		nullptr,
		[this](
			AsyncWebServerRequest *request, uint8_t *data, size_t length, size_t index, size_t total)
		{
			if (index) return;
			if (length != total)
				sendMessage(request, 400, "Robot ID must fit in one request chunk");
			else
				registerRobot(request, data, length);
		});
	addJsonHandler("/color",
		[this](AsyncWebServerRequest *request, JsonVariant &json) { handleColor(request, json); });
}

void WebServer::setupToneEndpoints()
{
	server.on("/beep", AsyncWebRequestMethod::HTTP_POST, [](AsyncWebServerRequest *request) {
    speaker.queueChime();
    request->send(200, "text/plain", "OK: Chime Queued");
  });
	// Asked for by the web app, so it plays even while the web app suppresses Luke's own voice
	server.on("/speak", AsyncWebRequestMethod::HTTP_GET, [](AsyncWebServerRequest *request) {
    if (!request->hasParam("phrase"))
      request->send(400, "text/plain", "Missing 'phrase' param");
    else if (!speaker.speakPhrase(request->getParam("phrase")->value(), true))
      request->send(400, "text/plain", "Unknown phrase, see /swagger for the list");
    else
      request->send(200, "text/plain", "OK");
  });
  server.on("/play_audio", AsyncWebRequestMethod::HTTP_POST, [](AsyncWebServerRequest *request) {
		request->send(200, "text/plain", "Stream Accepted");
    },
    NULL,
    [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
      if (speaker.audioRingBuffer != NULL && len > 0)
      {
        xRingbufferSend(speaker.audioRingBuffer, data, len, pdMS_TO_TICKS(100));
      }
    }
  );
}

static void setPhrase(JsonDocument &document, const char *name, const char *text, const AudioPhrase *phrase)
{
	if (phrase)
	{
		document[name] = phrase->name;
		document[text] = phrase->text;
	}
	else
	{
		document[name] = nullptr;
		document[text] = nullptr;
	}
}

static void sendVoiceState(AsyncWebServerRequest *request)
{
	JsonDocument document;
	const AudioPhrase *speaking = speaker.speaking();
	document["speaking"] = speaking != nullptr;
	setPhrase(document, "phrase", "text", speaking);
	document["error"] = speaking && speaking->error;
	document["spoken"] = speaker.spokenCount();
	setPhrase(document, "last_phrase", "last_text", speaker.lastSpoken());
	document["listening"] = listener.isListening();
	document["suppressed"] = speaker.suppressed();
	document["suppressed_seconds"] = (speaker.suppressedMsLeft() + 999) / 1000;
	sendJson(request, document);
}

// The web app shows what Luke says (GET), and keeps him quiet while it talks to the user itself (POST)
void WebServer::setupVoiceEndpoints()
{
	server.on("/voice", AsyncWebRequestMethod::HTTP_GET, sendVoiceState);
	addJsonHandler("/voice",
		[](AsyncWebServerRequest *request, JsonVariant &json)
		{
			JsonObject object = json.as<JsonObject>();
			if (!checkFields(request, object, {"suppress"})) return;
			if (!object["suppress"].is<bool>())
			{
				sendMessage(request, 400, "suppress must be true or false");
				return;
			}
			speaker.suppress(object["suppress"].as<bool>());
			sendVoiceState(request);
		});
}

void WebServer::setupCalibrationEndpoints()
{
	server.on(
		"/intrinsics", AsyncWebRequestMethod::HTTP_GET, [this](AsyncWebServerRequest *request) { getIntrinsics(request); });
	server.on(
		"/extrinsics", AsyncWebRequestMethod::HTTP_GET, [this](AsyncWebServerRequest *request) { getExtrinsics(request); });
	addJsonHandler("/intrinsics",
		[this](AsyncWebServerRequest *request, JsonVariant &json) { setIntrinsics(request, json); });
	addJsonHandler("/extrinsics",
		[this](AsyncWebServerRequest *request, JsonVariant &json) { setExtrinsics(request, json); });
}

static String readRobotId(const uint8_t *data, size_t length)
{
	String robotId(reinterpret_cast<const char *>(data), length);
	robotId.trim();
	return robotId;
}

bool WebServer::savePairing(const String &robotId)
{
	if (!preferences.begin("pairing", false)) return false;
	bool saved = preferences.putString("robot_mac", robotId) == robotId.length();
	preferences.end();
	return saved;
}

void WebServer::registerRobot(AsyncWebServerRequest *request, uint8_t *data, size_t length)
{
	if (length > 96 || (length && !data))
	{
		sendMessage(request, 400, "Robot ID must contain at most 96 characters");
		return;
	}
	String incomingRobotId = length ? readRobotId(data, length) : String();
	if (!incomingRobotId.length())
		resetPairing(request);
	else
		pairRobot(request, incomingRobotId);
}

void WebServer::pairRobot(AsyncWebServerRequest *request, const String &incomingRobotId)
{
	if (wifi.isPaired && wifi.savedRobotMac.length() > 0 && incomingRobotId != wifi.savedRobotMac)
	{
		request->send(409, "text/plain", "LOCKED: Vision is paired to " + wifi.savedRobotMac);
		return;
	}
	if (!wifi.isPaired && !savePairing(incomingRobotId))
	{
		sendMessage(request, 500, "Failed to save robot pairing");
		return;
	}
	wifi.savedRobotMac = incomingRobotId;
	wifi.isPaired = true;
	wifi.robotIP = request->client()->remoteIP();
	wifi.announceDNS();
	String responseData = serializeParameters();
	request->send(200, "application/json", responseData);
}

void WebServer::resetPairing(AsyncWebServerRequest *request)
{
	bool cleared = preferences.begin("pairing", false);
	if (cleared)
	{
		cleared = !preferences.isKey("robot_mac") || preferences.remove("robot_mac");
		preferences.end();
	}
	if (!cleared)
	{
		sendMessage(request, 500, "Failed to clear robot pairing");
		return;
	}
	wifi.savedRobotMac = "";
	wifi.isPaired = false;
	wifi.robotIP = uint32_t(0);
	if (esp_wifi_restore() != ESP_OK)
	{
		sendMessage(request, 500, "Pairing cleared; failed to clear WiFi settings. Retry reset.");
		return;
	}
	request->onDisconnect([this]() { resetRequested.store(true); });
	sendMessage(request, 200, "Pairing and WiFi cleared; restarting for ESP-NOW setup");
}

void WebServer::getIntrinsics(AsyncWebServerRequest *request)
{
	AsyncResponseStream *response = request->beginResponseStream("application/json");
	JsonDocument document;
	document["fx"] = camParams.fx;
	document["fy"] = camParams.fy;
	document["cx"] = camParams.cx;
	document["cy"] = camParams.cy;
	document["d1"] = camParams.distortion1;
	document["d2"] = camParams.distortion2;
	document["d3"] = camParams.distortion3;
	document["d4"] = camParams.distortion4;
	document["d5"] = camParams.distortion5;
	serializeJson(document, *response);
	request->send(response);
}

void WebServer::getExtrinsics(AsyncWebServerRequest *request)
{
	AsyncResponseStream *response = request->beginResponseStream("application/json");
	JsonDocument document;
	document["offset_x"] = camParams.offsetx;
	document["offset_y"] = camParams.offsety;
	document["offset_z"] = camParams.offsetz;
	document["roll"] = camParams.optimised_angle;
	document["pitch"] = camParams.camera_angle;
	document["yaw"] = camParams.yaw;
	document["arm1Error"] = camParams.arm1Error;
	document["arm2Error"] = camParams.arm2Error;
	document["leadScrewDispError"] = camParams.leadScrewDispError;
	document["leadScrewAngleError"] = camParams.leadScrewAngleError;
	serializeJson(document, *response);
	request->send(response);
}

bool WebServer::readColor(AsyncWebServerRequest *request, JsonObject object, int values[3], LEDMode &ledMode)
{
	if (!checkFields(request, object, {"r", "g", "b", "mode"})) return false;
	const bool hasColor =
		!object["r"].isUnbound() || !object["g"].isUnbound() || !object["b"].isUnbound();
	if (!hasColor && object["mode"].isUnbound())
	{
		sendMessage(request, 400, "Supply r, g, b or an animation mode");
		return false;
	}
	for (const char *name : {"r", "g", "b"})
		if (hasColor && (!object[name].is<int>() || !numberInRange(object[name], 0, 255)))
		{
			sendMessage(
				request, 400, String(name) + " is required and must be an integer between 0 and 255");
			return false;
		}
	if (!readColorMode(request, object["mode"], ledMode)) return false;
	values[0] = object["r"] | 255;
	values[1] = object["g"] | 255;
	values[2] = object["b"] | 255;
	return true;
}

bool WebServer::readColorMode(AsyncWebServerRequest *request, JsonVariant value, LEDMode &ledMode)
{
	if (!value.isUnbound() && !value.is<const char *>())
	{
		sendMessage(request, 400, "mode must be a supported animation name");
		return false;
	}
	const String mode = value | "solid";
	ledMode = parseModeString(mode);
	if (ledMode == LEDMode::SOLID && mode != "solid")
	{
		sendMessage(request, 400,
			"mode must be solid, blink, white_swap, rgb_slow, rgb_fast, rgbw_slow, or rgbw_fast");
		return false;
	}
	return true;
}

void WebServer::handleColor(AsyncWebServerRequest *request, JsonVariant &json)
{
	int values[3];
	LEDMode ledMode;
	if (!readColor(request, json.as<JsonObject>(), values, ledMode)) return;
	targetR = values[0];
	targetG = values[1];
	targetB = values[2];
	step = 0;
	mode = (targetR || targetG || targetB) ? ledMode : LEDMode::SOLID;
	setPixels(targetR, targetG, targetB);
	request->send(200);
}

void WebServer::setIntrinsics(AsyncWebServerRequest *request, JsonVariant &json)
{
	JsonObject values = json.as<JsonObject>();
	if (!values.isNull())
	{
		camParams.fx = values["fx"];
		camParams.fy = values["fy"];
		camParams.cx = values["cx"];
		camParams.cy = values["cy"];
		camParams.distortion1 = values["d1"];
		camParams.distortion2 = values["d2"];
		camParams.distortion3 = values["d3"];
		camParams.distortion4 = values["d4"];
		camParams.distortion5 = values["d5"];
		saveIntrinsics();
		request->send(200, "application/json",
			"{\"status\":\"ready\",\"message\":\"Intrinsics updated successfully\"}");
	}
	else
	{
		request->send(
			400, "application/json", "{\"status\":\"error\",\"message\":\"Invalid intrinsics data\"}");
	}
}

void WebServer::setExtrinsics(AsyncWebServerRequest *request, JsonVariant &json)
{
	JsonObject values = json.as<JsonObject>();
	if (!values.isNull())
	{
		camParams.offsetx = values["offset_x"] | 0.0;
		camParams.offsety = values["offset_y"] | 0.0;
		camParams.offsetz = values["offset_z"] | 0.0;
		camParams.camera_angle = values["pitch"] | 0.0;
		camParams.optimised_angle = values["roll"] | 0.0;
		camParams.yaw = values["yaw"] | 0.0;
		camParams.arm1Error = values["arm1Error"] | 0.0;
		camParams.arm2Error = values["arm2Error"] | 0.0;
		camParams.leadScrewDispError = values["leadScrewDispError"] | 0.0;
		camParams.leadScrewAngleError = values["leadScrewAngleError"] | 0.0;
		saveExtrinsics();
		request->send(200, "application/json",
			"{\"status\":\"ready\",\"message\":\"Extrinsics updated successfully\"}");
	}
	else
	{
		request->send(
			400, "application/json", "{\"status\":\"error\",\"message\":\"Invalid extrinsics data\"}");
	}
}

void WebServer::loop()
{
	updatePage.loop();
	connection->loop();
	if (resetRequested.exchange(false)) ESP.restart();
}

void WebServer::saveIntrinsics()
{
	preferences.begin("pairing", false);
	preferences.putFloat("fx", camParams.fx);
	preferences.putFloat("fy", camParams.fy);
	preferences.putFloat("cx", camParams.cx);
	preferences.putFloat("cy", camParams.cy);
	preferences.putFloat("d1", camParams.distortion1);
	preferences.putFloat("d2", camParams.distortion2);
	preferences.putFloat("d3", camParams.distortion3);
	preferences.putFloat("d4", camParams.distortion4);
	preferences.putFloat("d5", camParams.distortion5);
	preferences.end();
}

void WebServer::saveExtrinsics()
{
	preferences.begin("pairing", false);
	preferences.putFloat("ox", camParams.offsetx);
	preferences.putFloat("oy", camParams.offsety);
	preferences.putFloat("oz", camParams.offsetz);
	preferences.putFloat("ang", camParams.camera_angle);
	preferences.putFloat("opt_ang", camParams.optimised_angle);
	preferences.putFloat("yaw", camParams.yaw);
	preferences.putFloat("arm1Error", camParams.arm1Error);
	preferences.putFloat("arm2Error", camParams.arm2Error);
	preferences.putFloat("leadScrewDispError", camParams.leadScrewDispError);
	preferences.putFloat("leadScrewAngleError", camParams.leadScrewAngleError);
	preferences.end();
}

void WebServer::addJsonHandler(const char *uri, ArJsonRequestHandlerFunction callback)
{
	auto *handler = new AsyncCallbackJsonWebHandler(uri, callback);
	handler->setMethod(AsyncWebRequestMethod::HTTP_POST);
	handler->setMaxContentLength(8192);
	handler->addMiddleware(
		[](AsyncWebServerRequest *request, ArMiddlewareNext next)
		{
			next();
			const auto *response = request->getResponse();
			if (!response) return;
			if (response->code() == 413)
			{
				sendMessage(request, 400, "JSON body must not exceed 8192 bytes");
				return;
			}
			if (response->code() != 400) return;
			if (!request->_tempObject)
			{
				sendMessage(request, 400, "JSON request body is required");
				return;
			}
			JsonDocument document;
			const auto error =
				deserializeJson(document, static_cast<const char *>(request->_tempObject));
			if (error) sendMessage(request, 400, String("Malformed JSON: ") + error.c_str());
		});
	server.addHandler(handler);
}

void WebServer::setupDocumentationEndpoints()
{
	server.on("/", AsyncWebRequestMethod::HTTP_GET, [](AsyncWebServerRequest *request) { request->redirect("/swagger"); });
	server.on("/swagger.json", AsyncWebRequestMethod::HTTP_GET,
		[](AsyncWebServerRequest *request) { request->send(200, "application/json", openApiJSON); });
	server.on("/swagger", AsyncWebRequestMethod::HTTP_GET,
		[](AsyncWebServerRequest *request) { request->send(200, "text/html", swaggerUi); });
}
