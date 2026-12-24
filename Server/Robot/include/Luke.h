#pragma once
#include <constants.h>
#include <Adafruit_NeoPixel.h>
#include <Arduino.h>
#include <atomic>
#include "motion.h"
#include <freertos/semphr.h>
#include "dcMotor.h"
#include "servo.h"
#include "kinematics.h"
#include "gamepad.h"
#include "esp_rom_gpio.h"
#include "soc/usb_periph.h"
#include "driver/gpio.h"
#include <vector>

namespace lukeRobot
{
	enum LEDMode
	{
		SOLID = 0,
		BLINK = 1,
		WHITE_SWAP = 2,
		RGB_SLOW = 3,
		RGB_FAST = 4,
		RGBW_SLOW = 5,
		RGBW_FAST = 6
	};
	enum class FanState : bool
	{
		OFF = LOW,
		ON = HIGH
	};

	class Luke
	{
	public:
		Luke();
		uint8_t ledColor[3] = {0, 0, 0};
		float requiredX = 350, requiredY = 0, requiredZ = 150;
		float tempX = requiredX, tempY = requiredY, tempZ = requiredZ;
		char lastError[128] = "";
		Adafruit_NeoPixel strip;
		Parameters parameters;
		LEDMode ledMode;
		GripperType gripperType = GripperType::NO_GRIPPER;
		FanState fanState;
		bool begin();

		bool initialized() const
		{
			return _initialized.load();
		}

		void writeJointLimits(JsonObject object) const;
		bool stopped() const
		{
			return _servo.stopped.load();
		}

		void stop();
		bool moving();
		bool prepareRestart();
		void updateEnded();
		void cancel();
		MotionResult release();
		void resetError();
		bool needsRelease() const
		{
			return stopped() || _dcMotor.stalled;
		}

		MotionResult execute(const Motion &motion, MotionMode mode = MotionMode::Wait);

		MotionResult move(float targetX, float targetY, float targetZ, float speed = 65,
			MotionMode mode = MotionMode::Wait)
		{
			return execute(Motion("Move", {Command::move(targetX, targetY, targetZ, speed)}), mode);
		}

		MotionResult trajectory(float targetX, float targetY, float targetZ, float clearance = 80,
			float speed = 65, MotionMode mode = MotionMode::Wait)
		{
			return execute(
				Motion("Trajectory", {Command::trajectory(targetX, targetY, targetZ, clearance, speed)}),
				mode);
		}

		MotionResult moveJoints(const Command &joints, MotionMode mode = MotionMode::Wait)
		{
			if (joints.type != CommandType::Joints)
			{
				MotionResult result;
				result.code = 400;
				strcpy(result.error, "Expected joints command");
				return result;
			}
			return execute(Motion("Joints", {joints}), mode);
		}

		MotionResult grip(float percent, MotionMode mode = MotionMode::Wait, float torque = 45)
		{
			return execute(Motion("Grip", {Command::grip(percent, torque)}), mode);
		}

		bool parameterSnapshot(JsonObject object);
		MotionResult configureParameters(JsonObjectConst object);
		void motionSnapshot(JsonDocument &document);
		void acceptedMotion(JsonObject object, bool resumed);
		void colorSnapshot(JsonObject color) const;
		void appendErrors(JsonArray errors);
		void updateAcceleration();
		void updateDCSpeed();
		void setupLEDS();
		void updateLEDs();
		LEDMode parseModeString(const String &mode);
		void ledStrip(int red, int green, int blue, LEDMode mode = LEDMode::SOLID);
		void fanControl(FanState state);
		uint8_t getDetectedMotorCount() const;
		bool isMotorDetected(byte id) const;
		bool isJointAngleValid(byte id, float angle) const;
		bool ledsInitialized() const;
		bool dcMotorInitialized() const
		{
			return _dcMotorInitialized;
		}
		bool identifyGripper();
		bool calibrateGripper();
		void changeValue(String &inputString);
		void increDecreValue(char str, String &inputString, int sign);

	private:
		struct Waiter
		{
			SemaphoreHandle_t signal;
			MotionResult result;
		};

		bool _teachMode = false;
		std::vector<Command> _taughtCommands;
		std::vector<uint8_t> _taughtStepSizes;
		float _lastTaughtGrip = NAN;
		Command _jogRate{};
		uint32_t _lastJogMs = 0;
		void stepGamepad(Command &command, uint32_t now, char *error, size_t size);
		void handleTeachButtons(const Gamepad::GamepadState &state);
		void recordTaughtPoint();
		void deleteLastTaughtPoint();
		void playTaughtProgram();
		void flipArmElbow();
		MotionResult configureIdleParameters(JsonObjectConst object);
		MotionResult resumeMotion(const Motion &motion);
		bool validateSubmission(const Motion &motion, MotionMode mode, MotionResult &result);
		MotionResult queueMotion(const Motion &motion, MotionMode mode, Waiter &waiter);
		bool checkServo(unsigned index, bool measured, char *error, size_t size);
		bool columnAvailable(bool includePending) const;
		bool validateCommand(const Command &command, JointParameters &joints, Coordinates &pose,
			bool checkPath, bool includePending, char *error, size_t size);
		bool validateJoints(const Command &command, JointParameters &joints, Coordinates &pose,
			bool includePending, char *error, size_t size);
		float reachableHeight(float z);
		bool isReachable(float x, float y, float z);
		Command pathPoint(const Command &command, const Coordinates &start, float progress);
		bool validateCartesian(const Command &command, JointParameters &joints, Coordinates &pose,
			bool checkPath, bool includePending, char *error, size_t size);
		float sampleServo(byte id, int &temperature);
		void cachePosition(const float positions[6], const int temperatures[6], uint8_t available,
			const char errors[6][128]);
		void setAngleTarget(unsigned index, float angle);
		bool prepareTargets(const Command &command, char *error, size_t size);
		bool prepareCartesianTargets(const Command &command, char *error, size_t size);
		bool sendServoTargets(float percentage, float &expectedSeconds, char *error, size_t size);
		void notifyMotionWaiter(MotionQueue::Item &item);
		void applyReplacement();
		void applyStop();
		void applyCancel();
		void processMotion(char *error, size_t size);
		void startMotionCommand(const Command &command, uint32_t now, char *error, size_t size);
		bool advanceTrajectory(const Command &command, uint32_t now, char *error, size_t size);
		float targetDistance(bool &reached, char *error, size_t size);
		void updateGripContact(const Command &command, uint32_t now, char *error, size_t size);
		void checkMotionProgress(const Command &command, uint32_t now, bool pathDone, bool reached,
			float distance, char *error, size_t size);
		void failMotion(const Command &command, const char *error);
		void writeMotorPositions(JsonArray motors);
		void writePosition(JsonDocument &doc);
		SemaphoreHandle_t _motionMutex = xSemaphoreCreateMutex();
		SemaphoreHandle_t _positionMutex = xSemaphoreCreateMutex();
		MotionQueue _motions;
		uint32_t _lastMotionIssuedAt = 0;
		bool _armPositive = true;
		bool _hasMotion = false;
		std::atomic<bool> _initialized{false}, _busy{false}, _updating{false};
		std::atomic<uint32_t> _ledSetting{0};
		float _measured[6] = {NAN, NAN, NAN, NAN, NAN, NAN};
		char _motorErrors[6][128] = {};
		uint8_t _motorTemperatures[6] = {}, _motorMovingMask = 0;
		JointParameters _commandedJoints{0.0f, 0.0f, 0.0f, true, true};
		int _gripLoad = 0;
		std::atomic<uint8_t> _availableMask{0};
		Coordinates _measuredCartesian{NAN, NAN, NAN};
		float _measuredColumn = NAN;
		bool _replacePending = false;
		bool _cancelPending = false;
		std::atomic<bool> _stopPending{false};
		uint32_t _activeId = 0, _commandStart = 0, _settledSince = 0, _progressTime = 0;
		unsigned _activeCommand = 0;
		uint8_t _targetMask = 0;
		int _targets[6] = {};
		uint8_t _haltMask = 0, _haltSent = 0;
		int _haltTargets[6] = {};
		float _lastMeasured[6] = {NAN, NAN, NAN, NAN, NAN, NAN};
		float _targetColumn = NAN, _lastDistance = INFINITY;
		bool _gripClosing = false;
		uint32_t _contactSince = 0;
		Coordinates _trajectoryStart{};
		uint32_t _trajectoryDuration = 0, _commandTimeoutMs = 5000;
		void motionTick();
		void samplePosition();
		void stopMotion();
		void haltMotors();
		bool validateMotion(const Motion &motion, char *error, size_t size, bool includePending);
		bool issueCommand(const Command &command, char *error, size_t size);
		void finishMotion(MotionState state, const char *error = "");
		DcMotor _dcMotor;
		Servo _servo;
		Kinematics _kinematics;
		Gamepad _gamepad;
		bool _calibDC = false, _ledsInitialized = false, _dcMotorInitialized = false;
		uint8_t _step = 0;
		unsigned long _latLedUpdate = 0;
		TaskHandle_t _lukeTaskHandle = nullptr;
		static void lukeTaskWrapper(void *parameters);
		void gamepadUpdate();
		void releaseByGamepad(bool pressed);
		uint32_t _releaseSince = 0;
		bool _releaseArmed = false, _gamepadStarted = false;
		bool failInitialization(const char *error);
		bool home();
		bool homingStopped();
		const char *reasonToWait();
		void waitForRelease();
		void loadCalibration();
		bool initializeMotors();
		bool queueHomedPose();
		bool parkHomedPose();
		bool handColumnClearance();
		bool waitForClearance(byte id, int target);
		void stopColumnHoming();
		void startColumnHoming(bool up);
		bool columnHomingFault(bool up, uint32_t started, uint32_t &faultSince);
		bool seekColumnEnd(bool up);
		bool saveColumnCalibration();
		bool homeColumn(bool calibrate);
		const char *columnError() const;
		void rehomeColumn();
		std::atomic<bool> _homeColumnPending{false};
		bool _rehoming = false;
	};
} // namespace lukeRobot
