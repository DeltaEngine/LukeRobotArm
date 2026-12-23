#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "constants.h"
class Preferences;

namespace lukeRobot
{
	class Parameters
	{
	public:
		enum class RobotParam : uint8_t
		{
			BASE_HEIGHT,
			LEAD_SCREW_DISTANCE,
			ARM_ONE_LENGTH,
			ARM_TWO_LENGTH,
			GRIPPER_HEIGHT,
			MOVABLE_Z_DISTANCE,
			LIMIT_TORQUE_THRESHOLD,
			TARGET_VELOCITY_STEPS,
			TARGET_ACCELERATION,
			TARGET_TORQUE,
			DC_SPEED_FACTOR
		};
		float baseHeight = Constants::BASE_HEIGHT;
		float leadScrewDistance = Constants::LEAD_SCREW_DISTANCE;
		float armOneLength = Constants::ARM_ONE_LENGTH;
		float armTwoLength = Constants::ARM_TWO_LENGTH;
		float gripperHeight = Constants::GRIPPER_HEIGHT;
		float movableZDistance = Constants::MOVABLE_Z_DISTANCE;
		float cameraHeight = 5.201f;
		float dcSpeedFactor = 1;
		uint16_t limitTorqueThreshold = Constants::LIMIT_TORQUE_THRESHOLD;
		uint16_t targetVelocitySteps = Constants::TARGET_VELOCITY_STEPS;
		uint16_t targetAcceleration = Constants::TARGET_ACCELERATION;
		uint16_t targetTorque = Constants::TARGET_TORQUE;
		uint16_t servoOneVelocity = 2 * Constants::TARGET_VELOCITY_STEPS;
		uint16_t servoOneAcceleration = 2 * Constants::TARGET_ACCELERATION;
		uint16_t minStepsToFullSpeed1 = 0;
		uint16_t minStepsToFullSpeed2 = 0;
		Constants::GripperType gripper = Constants::GripperType::NO_GRIPPER;
		Parameters();
		void begin(Constants::GripperType GripperType);
		void updateGripperType(Constants::GripperType gripperType);
		void updateParameters(RobotParam parameter, float newValue);
		bool saveParameters() const;
		void writeJson(JsonObject object, bool writableOnly = false) const;
		bool applyJson(JsonObjectConst object, String &error);

	private:
		void loadSavedParameters(Preferences &preferences);
		void loadMotionSettings(Preferences &preferences);
		void updateMotionDistances();
		bool updateGeometry(RobotParam parameter, float value);
		void changeVelocity(float value);
		void changeAcceleration(float value);
	};
} // namespace lukeRobot
