#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "Listener.h"

// Carries out voice commands: speaks the reply and moves the robot through its HTTP API (GET /position,
// POST /connect, /move and /disconnect on wifi.robotIP). Positions taught by voice are kept in Preferences ("voice"), so they survive restarts.
class RobotCommands
{
public:
	void begin();
	void handle(VoiceCommand command);

private:
	struct Pose
	{
		float x, y, z, base, grip;
	};
	enum class PoseStatus
	{
		Known,
		ArmNotReady,
		Unreachable
	};
	QueueHandle_t queue = nullptr;
	// Where the last relative move was sent, so "move up" twice while moving adds up instead of restarting
	Pose lastTarget{};
	bool hasLastTarget = false;
	static void task(void *param);
	void execute(VoiceCommand command);
	PoseStatus readPose(Pose &pose, bool &moving);
	PoseStatus readStartPose(Pose &pose);
	static void sayProblem(PoseStatus status);
	// Only one client at a time moves the robot. The voice connects for a command and lets go when the arm has arrived.
	String token;
	// It answers 404 to /connect and /stop and needs no token
	bool isOldRobot = false;
	int post(const char *path, const String &body, String &answer);
	bool connect();
	void disconnectWhenDone();
	bool sendMotion(JsonDocument &motion);
	void moveBy(const char *reply, float dx, float dy, float dz);
	void rotateBy(float degrees);
	void grip(const char *reply, float percent);
	void stop();
	void storePose(const char *key, const char *reply);
	void moveToPose(const char *key, const char *reply);
	void storeInPath();
	void repeatPath();
	void clearPositions();
	void sayIpAddresses();
};

extern RobotCommands robotCommands;
