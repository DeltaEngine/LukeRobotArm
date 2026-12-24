#include "WebServer.h"
#include "OwnNames.h"
#include "OpenApi.h"
#include "setup.h"
#include <WiFi.h>
#include <esp_app_desc.h>
#include <cmath>
#include <cstring>
#include <initializer_list>

WebServer::WebServer(lukeRobot::Luke &luke, AsyncWebServer &server) : server(server), luke(luke) {}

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

static bool optionalPercentage(
	AsyncWebServerRequest *request, JsonVariant value, float &percentage, const char *name)
{
	if (value.isUnbound()) return true;
	if (!numberInRange(value, 1, 100))
	{
		sendMessage(request, 400, String(name) + " must be 1..100 percent");
		return false;
	}
	percentage = value;
	return true;
}

static bool parseCartesian(
	AsyncWebServerRequest *request, JsonObject object, lukeRobot::Command &command, bool trajectory)
{
	using namespace lukeRobot;
	if (!checkFields(request, object, {"type", "x", "y", "z", "clearance_z", "speedPercentage"}))
		return false;
	for (const char *key : {"x", "y", "z"})
		if (!object[key].is<float>() || !std::isfinite(object[key].as<float>()))
		{
			sendMessage(request, 400, String(key) + " must be finite millimeters");
			return false;
		}
	command = Command::move(object["x"], object["y"], object["z"]);
	if (trajectory)
	{
		if (!object["clearance_z"].is<float>() || !std::isfinite(object["clearance_z"].as<float>()))
		{
			sendMessage(request, 400, "trajectory requires finite clearance_z");
			return false;
		}
		command.type = CommandType::Trajectory;
		command.clearance_z = object["clearance_z"];
	}
	else if (!object["clearance_z"].isUnbound())
	{
		sendMessage(request, 400, "clearance_z applies only to trajectory");
		return false;
	}
	return true;
}

static bool parseJoints(
	AsyncWebServerRequest *request, JsonObject object, lukeRobot::Command &command)
{
	if (!checkFields(
				request, object, {"type", "j1", "j2", "j3", "j4", "j5", "p", "speedPercentage"}))
		return false;
	command.type = lukeRobot::CommandType::Joints;
	for (unsigned index = 0; index < 5; ++index)
	{
		String key = "j" + String(index + 1);
		if (object[key].isUnbound()) continue;
		if (!object[key].is<float>() || !std::isfinite(object[key].as<float>()))
		{
			sendMessage(request, 400, key + " must be a finite angle");
			return false;
		}
		command.angles[index] = object[key];
		command.jointMask |= 1 << index;
	}
	if (!object["p"].isUnbound())
	{
		if (!object["p"].is<float>() || !std::isfinite(object["p"].as<float>()))
		{
			sendMessage(request, 400, "p must be finite column displacement");
			return false;
		}
		command.p = object["p"];
	}
	return true;
}

static bool parseGrip(
	AsyncWebServerRequest *request, JsonObject object, lukeRobot::Command &command)
{
	if (!checkFields(request, object, {"type", "percent", "torque", "speedPercentage"}))
		return false;
	if (!numberInRange(object["percent"], 0, 100))
	{
		sendMessage(request, 400, "percent must be 0 (closed) to 100 (open)");
		return false;
	}
	command = lukeRobot::Command::grip(object["percent"]);
	return optionalPercentage(request, object["torque"], command.torque, "torque");
}

static bool parseCommand(
	AsyncWebServerRequest *request, JsonObject object, lukeRobot::Command &command)
{
	if (object.isNull())
	{
		sendMessage(request, 400, "Each command must be an object");
		return false;
	}
	const char *type = object["type"];
	bool valid;
	if (!strcmp(type, "move") || !strcmp(type, "trajectory"))
		valid = parseCartesian(request, object, command, !strcmp(type, "trajectory"));
	else if (!strcmp(type, "joints"))
		valid = parseJoints(request, object, command);
	else if (!strcmp(type, "grip"))
		valid = parseGrip(request, object, command);
	else
	{
		sendMessage(request, 400, "type must be move, trajectory, joints, or grip");
		return false;
	}

	return valid &&
				 optionalPercentage(request, object["speedPercentage"], command.speed, "speedPercentage");
}

static bool parseMotionMode(
	AsyncWebServerRequest *request, JsonObject root, lukeRobot::MotionMode &mode)
{
	const char *name = root["mode"] | "queue";
	if ((!root["mode"].isUnbound() && !root["mode"].is<const char *>()) ||
			(strcmp(name, "queue") && strcmp(name, "replace") && strcmp(name, "wait") &&
				strcmp(name, "resume")))
	{
		sendMessage(request, 400, "mode must be queue, replace, wait, or resume");
		return false;
	}
	mode = !strcmp(name, "resume")		? lukeRobot::MotionMode::Resume
				 : !strcmp(name, "replace") ? lukeRobot::MotionMode::Replace
																		: lukeRobot::MotionMode::Queue;
	return true;
}

static bool parseMotionCommands(
	AsyncWebServerRequest *request, JsonObject root, lukeRobot::Motion &motion)
{
	if (!root["commands"].is<JsonArray>())
	{
		sendMessage(request, 400, "commands must be an array");
		return false;
	}
	for (JsonVariant value : root["commands"].as<JsonArray>())
	{
		if (!value["type"].is<const char *>())
		{
			sendMessage(request, 400, "Each command requires type");
			return false;
		}
		if (motion.count == lukeRobot::Motion::MaxCommands)
		{
			sendMessage(request, 400, "Maximum 16 commands per motion");
			return false;
		}
		if (!parseCommand(request, value.as<JsonObject>(), motion.commands[motion.count]))
			return false;
		++motion.count;
	}
	return true;
}

static bool parseMotion(AsyncWebServerRequest *request, JsonObject root, lukeRobot::Motion &motion,
	lukeRobot::MotionMode &mode)
{
	if (root.isNull())
	{
		sendMessage(request, 400, "Expected JSON object");
		return false;
	}
	if (!parseMotionMode(request, root, mode)) return false;
	const char *description = root["description"] | "";
	if ((!root["description"].isUnbound() && !root["description"].is<const char *>()) ||
			strlen(description) > 96)
	{
		sendMessage(request, 400, "description must be a string of at most 96 bytes");
		return false;
	}
	strcpy(motion.description, description);
	if (!checkFields(request, root, {"description", "mode", "commands"})) return false;
	if (mode != lukeRobot::MotionMode::Resume) return parseMotionCommands(request, root, motion);
	if (!root["commands"].isUnbound())
	{
		sendMessage(request, 400, "Resume continues saved commands; omit commands");
		return false;
	}
	return true;
}

static const char MustStandStill[] = "Robot must stand still; wait or POST /stop";

bool WebServer::refuseWhileMoving(AsyncWebServerRequest *request)
{
	if (!luke.moving()) return false;
	sendMessage(request, 409, MustStandStill);
	return true;
}

void WebServer::initialize()
{
	server.addHandler(new OwnNames({"luke", mac}));
	connection = new Connection(server,
		{
			// Everybody may read, and everybody may stop at any time.
			[](AsyncWebServerRequest *request) { return request->method() != HTTP_GET && request->url() != "/stop"; },
			[this]() { return updatePage.running() || luke.moving(); },
			[this]() { luke.cancel(); },
		});
	server.addHandler(connection);
	updatePage.begin(server,
		[this](bool begins) -> const char *
		{
			if (luke.moving()) return MustStandStill;
			if (begins && !luke.prepareRestart())
				return "Base angle cannot be stored; move j1 between -80 and 80 first";
			return nullptr;
		},
		[this]() { luke.updateEnded(); });
	setupEndpoints();
	server.begin();
	Serial.println("HTTP server started");
}

void WebServer::addJsonHandler(const char *uri, ArJsonRequestHandlerFunction callback)
{
	auto *handler = new AsyncCallbackJsonWebHandler(uri, callback);
	handler->setMethod(HTTP_POST);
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

void WebServer::statusErrors(JsonArray errors, VisionStatus visionState)
{
	luke.appendErrors(errors);
	if (WiFi.status() != WL_CONNECTED) errors.add("WiFi disconnected");
	if (!luke.ledsInitialized()) errors.add("Failed to initialize NeoPixel LED buffer");
	if (visionState == VisionStatus::NOT_FOUND) errors.add("Vision not detected within 30 seconds");
	if (visionState == VisionStatus::TASK_FAILED)
		errors.add("Failed to start Vision discovery task");
}

// The website finds the robot with this. Contract/README.md says what it has to contain.
void WebServer::sendIdentity(AsyncWebServerRequest *request)
{
	char build[9] = {};
	esp_app_get_elf_sha256(build, sizeof(build));
	JsonDocument document;
	document["type"] = "luke-robot";
	document["version"] = 1;
	document["id"] = mac;
	document["host"] = mac + ".local";
	document["ip"] = WiFi.localIP().toString();
	document["ready"] = luke.initialized();
	document["api"] = "5.0.0";
	document["build"] = build;
	sendJson(request, document);
}

void WebServer::sendStatus(AsyncWebServerRequest *request)
{
	JsonDocument document;
	const bool initialized = luke.initialized();
	const auto visionState = visionStatus.load();
	JsonArray errors = document["errors"].to<JsonArray>();
	statusErrors(errors, visionState);
	document["status"] =
		errors.size() ? "Failed"
									: (initialized && visionState == VisionStatus::FOUND ? "Ready" : "Initializing");
	document["ip"] = WiFi.localIP().toString();
	document["servo_motors"] = luke.getDetectedMotorCount();
	document["dc_motor"] = luke.dcMotorInitialized();
	document["stopped"] = luke.stopped();
	document["release_needed"] = luke.needsRelease();
	luke.colorSnapshot(document["color"].to<JsonObject>());
	if (visionState == VisionStatus::FOUND)
		document["vision_ip"] = IPAddress(visionAddress.load()).toString();
	else
		document["vision_ip"] = nullptr;
	connection->show(request, document.as<JsonObject>());
	requestVisionSearch();
	sendJson(request, document);
}

void WebServer::handleMove(AsyncWebServerRequest *request, JsonVariant &json)
{
	lukeRobot::Motion motion;
	lukeRobot::MotionMode mode;
	if (!parseMotion(request, json.as<JsonObject>(), motion, mode)) return;
	auto result = luke.execute(motion, mode);
	if (!result)
	{
		sendMessage(request, result.code, result.error);
		return;
	}
	JsonDocument response;
	luke.acceptedMotion(response.to<JsonObject>(), mode == lukeRobot::MotionMode::Resume);
	sendJson(request, response);
}

bool WebServer::readColor(
	AsyncWebServerRequest *request, JsonObject object, int values[3], lukeRobot::LEDMode &ledMode)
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

bool WebServer::readColorMode(
	AsyncWebServerRequest *request, JsonVariant value, lukeRobot::LEDMode &ledMode)
{
	if (!value.isUnbound() && !value.is<const char *>())
	{
		sendMessage(request, 400, "mode must be a supported animation name");
		return false;
	}
	const String mode = value | "solid";
	ledMode = luke.parseModeString(mode);
	if (ledMode == lukeRobot::LEDMode::SOLID && mode != "solid")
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
	lukeRobot::LEDMode mode;
	if (!readColor(request, json.as<JsonObject>(), values, mode)) return;
	JsonDocument state;
	luke.appendErrors(state["errors"].to<JsonArray>());
	if (!state["errors"].as<JsonArray>().size())
		luke.ledStrip(values[0], values[1], values[2],
			(values[0] || values[1] || values[2]) ? mode : lukeRobot::LEDMode::SOLID);
	request->send(200);
}

static void handleMissingEndpoint(AsyncWebServerRequest *request)
{
	if (request->method() == HTTP_POST)
		for (const char *uri : {"/move", "/color", "/parameters"})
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
	server.on("/.well-known/luke", HTTP_GET, [this](AsyncWebServerRequest *request) { sendIdentity(request); });
	server.on("/status", HTTP_GET, [this](AsyncWebServerRequest *request) { sendStatus(request); });
	// The vision module calls this after it has found luke.local. Not for users.
	server.on("/register_vision", HTTP_GET,
		[](AsyncWebServerRequest *request)
		{
			// Only the caller's own address counts, and no browser: a foreign page could make one call this.
			if (!request->hasHeader("User-Agent") || request->getHeader("User-Agent")->value() != "ESP32HTTPClient")
				return sendMessage(request, 403, "Only the vision module registers itself");
			const IPAddress address = request->client()->remoteIP();
			visionAddress.store(uint32_t(address));
			visionStatus.store(VisionStatus::FOUND);
			Serial.printf("Vision registered from %s\n", address.toString().c_str());
			request->send(200, "text/plain", "ok");
		});
	server.on("/position", HTTP_GET,
		[this](AsyncWebServerRequest *request)
		{
			JsonDocument document;
			luke.motionSnapshot(document);
			sendJson(request, document);
		});
	server.on("/stop", HTTP_POST,
		[this](AsyncWebServerRequest *request)
		{
			luke.stop();
			sendMessage(request, 200, "Stopped; POST /release allows moving again");
		});
	server.on("/release", HTTP_POST,
		[this](AsyncWebServerRequest *request)
		{
			const auto result = luke.release();
			sendMessage(request, result.code, result.error[0] ? result.error : "Released");
		});
	server.on("/identify_gripper", HTTP_POST,
		[this](AsyncWebServerRequest *request)
		{
			if (refuseWhileMoving(request)) return;
			const bool detected = luke.identifyGripper();
			JsonDocument document;
			document["detected"] = detected;
			document["gripper"] = static_cast<int>(luke.gripperType);
			document["gripperHeight"] = luke.parameters.gripperHeight;
			sendJson(request, document, 200);
		});
	server.on("/calibrate_gripper", HTTP_POST,
		[this](AsyncWebServerRequest *request)
		{
			if (refuseWhileMoving(request)) return;
			if (luke.stopped())
			{
				sendMessage(request, 409, "Stopped; POST /release before moving");
				return;
			}
			if (luke.gripperType == lukeRobot::GripperType::NO_GRIPPER)
			{
				sendMessage(request, 409, "No gripper detected");
				return;
			}
			const BaseType_t created = xTaskCreate(
				[](void *param)
				{
					static_cast<lukeRobot::Luke *>(param)->calibrateGripper();
					vTaskDelete(nullptr);
				},
				"calGripper", 4096, &luke, 1, nullptr);
			if (created != pdPASS)
			{
				sendMessage(request, 500, "Failed to start gripper calibration task");
				return;
			}
			sendMessage(request, 200, "Gripper calibration started");
		});

	addJsonHandler("/move",
		[this](AsyncWebServerRequest *request, JsonVariant &json) { handleMove(request, json); });
	addJsonHandler("/color",
		[this](AsyncWebServerRequest *request, JsonVariant &json) { handleColor(request, json); });
	server.on(
		"/parameters", HTTP_GET, [this](AsyncWebServerRequest *request) { sendParameters(request); });
	addJsonHandler("/parameters", [this](AsyncWebServerRequest *request, JsonVariant &json)
		{ handleParameters(request, json); });
	setupDocumentationEndpoints();
	server.onNotFound(handleMissingEndpoint);
}

void WebServer::setupDocumentationEndpoints()
{
	server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) { request->redirect("/swagger"); });
	server.on("/swagger.json", HTTP_GET, [this](AsyncWebServerRequest *request)
		{
			request->send(200, "application/json",
				reinterpret_cast<const uint8_t *>(getOpenApiJSON()), strlen(getOpenApiJSON()));
		});
	server.on("/swagger", HTTP_GET,
		[this](AsyncWebServerRequest *request) { request->send(200, "text/html", getSwaggerUi()); });
}

const char *WebServer::getOpenApiJSON()
{
	return openApiJSON;
}

const char *WebServer::getSwaggerUi()
{
	return R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Luke Robot API</title><link rel="stylesheet" href="https://unpkg.com/swagger-ui-dist@4.5.0/swagger-ui.css"></head><body><div id="swagger-ui"></div><script src="https://unpkg.com/swagger-ui-dist@4.5.0/swagger-ui-bundle.js"></script><script>SwaggerUIBundle({url:'/swagger.json',dom_id:'#swagger-ui',validatorUrl:null});</script></body></html>)HTML";
}

void WebServer::loop()
{
	updatePage.loop();
	connection->loop();
}

void WebServer::resetByButton()
{
	if (updatePage.running()) return;
	Serial.println("Reset button: error and connection");
	if (connection) connection->drop();
	luke.resetError();
}

void WebServer::sendParameters(AsyncWebServerRequest *request)
{
	JsonDocument document;
	if (!luke.parameterSnapshot(document.to<JsonObject>()))
	{
		document["error"] = "Robot parameters are not initialized";
		sendJson(request, document, 409);
		return;
	}
	sendJson(request, document, 200);
}

void WebServer::handleParameters(AsyncWebServerRequest *request, JsonVariant &json)
{
	auto result = luke.configureParameters(json.as<JsonObjectConst>());
	if (result)
	{
		sendParameters(request);
		return;
	}
	JsonDocument document;
	document["error"] = result.error;
	sendJson(request, document, result.code);
}
