#include "RobotCommands.h"
#include <HTTPClient.h>
#include <Preferences.h>
#include "Audio.h"
#include "WifiConnection.h"
#include "debug.h"

RobotCommands robotCommands;

// Robot frame as seen from the front, check the signs on the robot: forward +x, left +y, up +z, rotate left +j1
static const float STEP_MM = 50;
static const float GRIP_CLOSED_PERCENT = 10;
static const float GRIP_OPEN_PERCENT = 60;
// Travel height for trajectories (stored positions, objects, repeat), raised to the highest z involved
static const float CLEARANCE_Z_MM = 80;
// "store position" path for "repeat movement"; each pose can need a trajectory and a grip, /move takes 16 commands
static const int MAX_PATH_POSES = 8;
static const uint32_t TARGET_FRESH_MS = 10000;

void RobotCommands::begin()
{
	queue = xQueueCreate(4, sizeof(VoiceCommand));
	xTaskCreatePinnedToCore(task, "robotCmd", 8192, this, 2, NULL, 0);
}

void RobotCommands::handle(VoiceCommand command)
{
	if (!queue) return;
	if (command == VoiceCommand::Stop)
	{
		xQueueReset(queue);
		xQueueSendToFront(queue, &command, 0);
	}
	else if (xQueueSend(queue, &command, 0) != pdTRUE)
		DebugPrint("RobotCommands: busy, command %d dropped\n", (int)command);
}

void RobotCommands::task(void *param)
{
	RobotCommands *self = static_cast<RobotCommands *>(param);
	VoiceCommand command;
	while (true)
		if (xQueueReceive(self->queue, &command, self->token.length() ? pdMS_TO_TICKS(1000) : portMAX_DELAY) == pdTRUE)
			self->execute(command);
		else
			self->disconnectWhenDone();
}

void RobotCommands::execute(VoiceCommand command)
{
	switch (command)
	{
	case VoiceCommand::Wake: speaker.speakPhrase("wake"); break;
	case VoiceCommand::Goodbye: speaker.speakPhrase("goodbye"); break;
	case VoiceCommand::StillListening: speaker.speakPhrase("still_listening"); break;
	case VoiceCommand::Greeting: speaker.speakPhrase("say_hi_luke"); break;
	case VoiceCommand::Commands: speaker.speakPhrase("commands"); break;
	case VoiceCommand::HowAreYou: speaker.speakPhrase("how_are_you"); break;
	case VoiceCommand::Name: speaker.speakPhrase("my_name"); break;
	case VoiceCommand::Thanks: speaker.speakPhrase("welcome"); break;
	case VoiceCommand::IpAddress: sayIpAddresses(); break;
	case VoiceCommand::MoveUp: moveBy("moving_up", 0, 0, STEP_MM); break;
	case VoiceCommand::MoveDown: moveBy("moving_down", 0, 0, -STEP_MM); break;
	case VoiceCommand::MoveLeft: moveBy("moving_left", 0, STEP_MM, 0); break;
	case VoiceCommand::MoveRight: moveBy("moving_right", 0, -STEP_MM, 0); break;
	case VoiceCommand::MoveForward: moveBy("moving_forward", STEP_MM, 0, 0); break;
	case VoiceCommand::MoveBackward: moveBy("moving_backward", -STEP_MM, 0, 0); break;
	case VoiceCommand::RotateLeft90: rotateBy(90); break;
	case VoiceCommand::RotateLeft45: rotateBy(45); break;
	case VoiceCommand::RotateLeft30: rotateBy(30); break;
	case VoiceCommand::RotateRight90: rotateBy(-90); break;
	case VoiceCommand::RotateRight45: rotateBy(-45); break;
	case VoiceCommand::RotateRight30: rotateBy(-30); break;
	case VoiceCommand::Grab: grip("grabbing", GRIP_CLOSED_PERCENT); break;
	case VoiceCommand::Release: grip("releasing", GRIP_OPEN_PERCENT); break;
	case VoiceCommand::Stop: stop(); break;
	case VoiceCommand::StorePosition: storeInPath(); break;
	case VoiceCommand::RepeatMovement: repeatPath(); break;
	case VoiceCommand::ClearPositions: clearPositions(); break;
	case VoiceCommand::StorePosition1: storePose("pos1", "position_stored"); break;
	case VoiceCommand::StorePosition2: storePose("pos2", "position_stored"); break;
	case VoiceCommand::StorePosition3: storePose("pos3", "position_stored"); break;
	case VoiceCommand::MoveToPosition1: moveToPose("pos1", "going_to_position"); break;
	case VoiceCommand::MoveToPosition2: moveToPose("pos2", "going_to_position"); break;
	case VoiceCommand::MoveToPosition3: moveToPose("pos3", "going_to_position"); break;
	case VoiceCommand::RememberCup: storePose("cup", "object_remembered"); break;
	case VoiceCommand::RememberBall: storePose("ball", "object_remembered"); break;
	case VoiceCommand::RememberBox: storePose("box", "object_remembered"); break;
	case VoiceCommand::RememberBin: storePose("bin", "object_remembered"); break;
	case VoiceCommand::MoveToCup: moveToPose("cup", "going_to_object"); break;
	case VoiceCommand::MoveToBall: moveToPose("ball", "going_to_object"); break;
	case VoiceCommand::MoveToBox: moveToPose("box", "going_to_object"); break;
	case VoiceCommand::MoveToBin: moveToPose("bin", "going_to_object"); break;
	}
}

static String robotUrl(const char *path)
{
	return "http://" + wifi.robotIP.toString() + path;
}

void RobotCommands::sayProblem(PoseStatus status)
{
	speaker.speakPhrase(status == PoseStatus::Unreachable ? "robot_unreachable" : "arm_not_ready");
}

// Known only with motors and a real position: Luke reports x, y and z as 0 while it doesn't know where the arm is,
// and nothing may be computed from that. base and grip are NAN when their motor is missing.
RobotCommands::PoseStatus RobotCommands::readPose(Pose &pose, bool &moving)
{
	if (wifi.robotIP == IPAddress(0, 0, 0, 0))
	{
		DebugPrint("RobotCommands: robot not found (luke.local)\n");
		return PoseStatus::Unreachable;
	}
	HTTPClient http;
	http.begin(robotUrl("/position"));
	http.setTimeout(2000);
	int code = http.GET();
	JsonDocument document;
	DeserializationError error = code == 200 ? deserializeJson(document, http.getString())
		: DeserializationError::InvalidInput;
	http.end();
	if (error)
	{
		DebugPrint("RobotCommands: GET /position -> HTTP %d\n", code);
		return PoseStatus::Unreachable;
	}
	pose.x = document["cartesian_mm"]["x"] | NAN;
	pose.y = document["cartesian_mm"]["y"] | NAN;
	pose.z = document["cartesian_mm"]["z"] | NAN;
	pose.base = NAN;
	pose.grip = NAN;
	for (JsonObject motor : document["motors"].as<JsonArray>())
		if (motor["name"] == "Base")
			pose.base = motor["angle"] | NAN;
		else if (motor["name"] == "Gripper")
			pose.grip = motor["percent"] | NAN;
	moving = !document["current_motion"].isNull() && document["current_motion"]["state"] != "Failed";
	size_t motors = document["motors"].as<JsonArray>().size();
	if (motors == 0 || isnan(pose.x) || isnan(pose.y) || isnan(pose.z) ||
		(pose.x == 0 && pose.y == 0 && pose.z == 0))
	{
		DebugPrint("RobotCommands: arm pose unknown (%d motors, x %.0f y %.0f z %.0f)\n", (int)motors, pose.x, pose.y,
			pose.z);
		return PoseStatus::ArmNotReady;
	}
	return PoseStatus::Known;
}

// Current pose, or the last target if the robot is still moving there
RobotCommands::PoseStatus RobotCommands::readStartPose(Pose &pose)
{
	bool moving = false;
	PoseStatus status = readPose(pose, moving);
	if (status == PoseStatus::Known && moving && hasLastTarget) pose = lastTarget;
	return status;
}

int RobotCommands::post(const char *path, const String &body, String &answer)
{
	HTTPClient http;
	http.begin(robotUrl(path));
	http.addHeader("Content-Type", "application/json");
	if (token.length()) http.addHeader("Authorization", "Bearer " + token);
	http.setTimeout(3000);
	const int code = http.POST(body);
	answer = http.getString();
	http.end();
	return code;
}

// False while somebody else is connected
bool RobotCommands::connect()
{
	if (token.length() || isOldRobot) return true;
	String answer;
	const int code = post("/connect", "", answer);
	JsonDocument document;
	if (code == 200 && !deserializeJson(document, answer)) token = document["token"] | "";
	isOldRobot = code == 404;
	return code == 200 || isOldRobot;
}

void RobotCommands::disconnectWhenDone()
{
	Pose pose;
	bool moving = false;
	if (readPose(pose, moving) == PoseStatus::Unreachable || moving) return;
	String answer;
	post("/disconnect", "", answer);
	token = "";
}

bool RobotCommands::sendMotion(JsonDocument &motion)
{
	String body, response;
	serializeJson(motion, body);
	int code = connect() ? post("/move", body, response) : 409;
	if (code == 401)
	{
		token = "";
		isOldRobot = false;
		code = connect() ? post("/move", body, response) : 409;
	}
	DebugPrint("RobotCommands: POST /move %s -> HTTP %d %s\n", body.c_str(), code, response.c_str());
	if (code == 200) return true;
	speaker.speakPhrase("move_failed");
	return false;
}

static JsonDocument newMotion(const char *description, const char *mode = "queue")
{
	JsonDocument motion;
	motion["description"] = String("voice: ") + description;
	motion["mode"] = mode;
	motion["commands"].to<JsonArray>();
	return motion;
}

void RobotCommands::moveBy(const char *reply, float dx, float dy, float dz)
{
	Pose pose;
	PoseStatus status = readStartPose(pose);
	if (status != PoseStatus::Known)
	{
		sayProblem(status);
		return;
	}
	speaker.speakPhrase(reply);
	pose.x += dx;
	pose.y += dy;
	pose.z += dz;
	JsonDocument motion = newMotion(reply);
	JsonObject move = motion["commands"].add<JsonObject>();
	move["type"] = "move";
	move["x"] = pose.x;
	move["y"] = pose.y;
	move["z"] = pose.z;
	hasLastTarget = sendMotion(motion);
	lastTarget = pose;
}

void RobotCommands::rotateBy(float degrees)
{
	Pose pose;
	bool moving = false;
	PoseStatus status = readPose(pose, moving);
	if (status != PoseStatus::Known || isnan(pose.base))
	{
		sayProblem(status == PoseStatus::Known ? PoseStatus::ArmNotReady : status);
		return;
	}
	speaker.speakPhrase(degrees > 0 ? "rotating_left" : "rotating_right");
	JsonDocument motion = newMotion(degrees > 0 ? "rotate left" : "rotate right");
	JsonObject joints = motion["commands"].add<JsonObject>();
	joints["type"] = "joints";
	joints["j1"] = pose.base + degrees;
	sendMotion(motion);
	hasLastTarget = false;
}

void RobotCommands::grip(const char *reply, float percent)
{
	if (wifi.robotIP == IPAddress(0, 0, 0, 0))
	{
		speaker.speakPhrase("robot_unreachable");
		return;
	}
	speaker.speakPhrase(reply);
	JsonDocument motion = newMotion(reply);
	JsonObject command = motion["commands"].add<JsonObject>();
	command["type"] = "grip";
	command["percent"] = percent;
	sendMotion(motion);
}

// /disconnect halts what the voice has started, /stop halts everything else. An older robot knows neither:
// "replace" cancels the running and queued motions. Its one command must not move the arm, so it sets the gripper
// to its measured opening, or the base to its measured angle without a gripper; never a reported xyz. Luke also
// stops listening (Listener::handle), so he says that even when there was no arm to stop.
void RobotCommands::stop()
{
	speaker.speakPhrase("stopping");
	hasLastTarget = false;
	if (wifi.robotIP != IPAddress(0, 0, 0, 0))
	{
		String answer;
		const bool ended = token.length() && post("/disconnect", "", answer) == 200;
		token = "";
		if (ended) return;
		const int code = post("/stop", "", answer);
		if (code == 200) return;
		isOldRobot = code == 404;
	}
	Pose pose;
	bool moving = false;
	PoseStatus status = readPose(pose, moving);
	if (status == PoseStatus::Unreachable || (isnan(pose.grip) && isnan(pose.base)))
	{
		DebugPrint("RobotCommands: no arm to stop\n");
		return;
	}
	JsonDocument motion = newMotion("stop", "replace");
	JsonObject hold = motion["commands"].add<JsonObject>();
	if (!isnan(pose.grip))
	{
		hold["type"] = "grip";
		hold["percent"] = pose.grip;
	}
	else
	{
		hold["type"] = "joints";
		hold["j1"] = pose.base;
	}
	sendMotion(motion);
}

void RobotCommands::storePose(const char *key, const char *reply)
{
	Pose pose;
	bool moving = false;
	PoseStatus status = readPose(pose, moving);
	if (status != PoseStatus::Known)
	{
		sayProblem(status);
		return;
	}
	Preferences preferences;
	preferences.begin("voice", false);
	preferences.putBytes(key, &pose, sizeof(pose));
	preferences.end();
	DebugPrint("RobotCommands: %s = x %.0f y %.0f z %.0f\n", key, pose.x, pose.y, pose.z);
	speaker.speakPhrase(reply);
}

static void addTrajectory(JsonArray commands, float x, float y, float z, float clearance)
{
	JsonObject trajectory = commands.add<JsonObject>();
	trajectory["type"] = "trajectory";
	trajectory["x"] = x;
	trajectory["y"] = y;
	trajectory["z"] = z;
	trajectory["clearance_z"] = clearance;
}

void RobotCommands::moveToPose(const char *key, const char *reply)
{
	Pose target;
	Preferences preferences;
	preferences.begin("voice", true);
	bool known = preferences.getBytes(key, &target, sizeof(target)) == sizeof(target);
	preferences.end();
	if (!known)
	{
		speaker.speakPhrase("unknown_position");
		return;
	}
	Pose pose;
	PoseStatus status = readStartPose(pose);
	if (status != PoseStatus::Known)
	{
		sayProblem(status);
		return;
	}
	speaker.speakPhrase(reply);
	JsonDocument motion = newMotion(key);
	addTrajectory(motion["commands"].as<JsonArray>(), target.x, target.y, target.z,
		max(CLEARANCE_Z_MM, max(pose.z, target.z)));
	hasLastTarget = sendMotion(motion);
	lastTarget = target;
}

void RobotCommands::storeInPath()
{
	Pose pose;
	bool moving = false;
	PoseStatus status = readPose(pose, moving);
	if (status != PoseStatus::Known)
	{
		sayProblem(status);
		return;
	}
	Pose path[MAX_PATH_POSES];
	Preferences preferences;
	preferences.begin("voice", false);
	int count = preferences.getBytes("path", path, sizeof(path)) / sizeof(Pose);
	if (count == MAX_PATH_POSES)
	{
		memmove(path, path + 1, sizeof(Pose) * (MAX_PATH_POSES - 1));
		count--;
	}
	path[count++] = pose;
	preferences.putBytes("path", path, sizeof(Pose) * count);
	preferences.end();
	DebugPrint("RobotCommands: path pose %d = x %.0f y %.0f z %.0f grip %.0f\n", count, pose.x, pose.y, pose.z,
		pose.grip);
	speaker.speakPhrase("position_stored");
}

// Visits the stored path poses in order, opening/closing the gripper where it was different when stored
void RobotCommands::repeatPath()
{
	Pose path[MAX_PATH_POSES];
	Preferences preferences;
	preferences.begin("voice", true);
	int count = preferences.getBytes("path", path, sizeof(path)) / sizeof(Pose);
	preferences.end();
	if (count == 0)
	{
		speaker.speakPhrase("nothing_to_repeat");
		return;
	}
	Pose pose;
	PoseStatus status = readStartPose(pose);
	if (status != PoseStatus::Known)
	{
		sayProblem(status);
		return;
	}
	float clearance = max(CLEARANCE_Z_MM, pose.z);
	for (int i = 0; i < count; i++) clearance = max(clearance, path[i].z);
	speaker.speakPhrase("repeating");
	JsonDocument motion = newMotion("repeat movement");
	JsonArray commands = motion["commands"].as<JsonArray>();
	float grip = pose.grip;
	for (int i = 0; i < count; i++)
	{
		addTrajectory(commands, path[i].x, path[i].y, path[i].z, clearance);
		if (!isnan(path[i].grip) && (isnan(grip) || fabsf(path[i].grip - grip) > 5))
		{
			JsonObject command = commands.add<JsonObject>();
			command["type"] = "grip";
			command["percent"] = path[i].grip;
			grip = path[i].grip;
		}
	}
	hasLastTarget = sendMotion(motion);
	lastTarget = path[count - 1];
}

void RobotCommands::clearPositions()
{
	Preferences preferences;
	preferences.begin("voice", false);
	preferences.clear();
	preferences.end();
	speaker.speakPhrase("positions_cleared");
}

// Digit by digit: "one nine two dot one six eight dot ..."
static void sayAddress(IPAddress address)
{
	String text = address.toString();
	for (unsigned i = 0; i < text.length(); i++)
		if (text[i] == '.')
			speaker.speakPhrase("dot");
		else
			speaker.speakPhrase(String("digit_") + text[i]);
}

// The robot's address (wifi.robotIP, found over mDNS) and this camera node's, or why there is none yet
void RobotCommands::sayIpAddresses()
{
	if (WiFi.status() != WL_CONNECTED)
	{
		speaker.speakPhrase("no_ip_address");
		speaker.speakPhrase(wifi.hasSavedWiFi ? "wifi_failed" : "setup_wifi");
		return;
	}
	if (wifi.robotIP == IPAddress(0, 0, 0, 0))
		speaker.speakPhrase("robot_ip_unknown");
	else
	{
		speaker.speakPhrase("robot_ip");
		sayAddress(wifi.robotIP);
	}
	speaker.speakPhrase("camera_ip");
	sayAddress(WiFi.localIP());
}
