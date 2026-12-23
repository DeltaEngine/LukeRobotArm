#include "debug.h"
#include "parameterConfig.h"
#include "constants.h"
#include <Preferences.h>
#include "setup.h"

namespace lukeRobot
{
	using namespace Constants;

	// getFloat logs an error for a missing key. These are optional until saveParameters runs.
	static float storedFloat(Preferences &preferences, const char *key, float fallback)
	{
		return preferences.isKey(key) ? preferences.getFloat(key, fallback) : fallback;
	}

	void Parameters::loadMotionSettings(Preferences &preferences)
	{
		limitTorqueThreshold = preferences.getUInt("limitTorque", LIMIT_TORQUE_THRESHOLD);
		targetVelocitySteps = preferences.getUInt("targetVelStep", TARGET_VELOCITY_STEPS);
		targetAcceleration = preferences.getUInt("targetAcc", TARGET_ACCELERATION);
		targetTorque = preferences.getUInt("targetTorque", TARGET_TORQUE);
		dcSpeedFactor = storedFloat(preferences, "dcSpeedFactor", 1.f);
		servoOneVelocity = 2 * targetVelocitySteps;
		servoOneAcceleration = 2 * targetAcceleration;
		if (targetAcceleration == 0)
		{
			targetAcceleration = 254;
			servoOneAcceleration = 254;
		}
		updateMotionDistances();
	}

	void Parameters::begin(GripperType gripperType)
  {
    Preferences preferences;
    preferences.begin("lukeStorage", false);
    baseHeight = storedFloat(preferences, "baseHt", BASE_HEIGHT);
    leadScrewDistance = storedFloat(preferences, "leadScrewDis", LEAD_SCREW_DISTANCE);
    armOneLength = storedFloat(preferences, "armOneLen", ARM_ONE_LENGTH);
    armTwoLength = storedFloat(preferences, "armTwoLen", ARM_TWO_LENGTH);
    movableZDistance = storedFloat(preferences, "movableZDis", MOVABLE_Z_DISTANCE);
    loadMotionSettings(preferences);
    preferences.end();
    updateGripperType(gripperType);
  }

  void Parameters::updateGripperType(GripperType gripperType)
  {
    Preferences preferences;
    preferences.begin("lukeStorage", false);
    gripper = gripperType;
    if (gripperType == GripperType::NO_GRIPPER)
      gripperHeight = storedFloat(preferences, "gripperHeight", GRIPPER_HEIGHT);
    else if (gripperType == GripperType::THREE_DOF)
      gripperHeight = GRIPPER_HEIGHT_3DOF;
    else
      gripperHeight = GRIPPER_HEIGHT;
    loadSavedParameters(preferences);
    preferences.end();
  }

	bool Parameters::updateGeometry(RobotParam parameter, float value)
	{
		switch (parameter)
		{
		case RobotParam::BASE_HEIGHT:
			baseHeight = value;
			return true;
		case RobotParam::LEAD_SCREW_DISTANCE:
			leadScrewDistance = value;
			return true;
		case RobotParam::ARM_ONE_LENGTH:
			armOneLength = value;
			return true;
		case RobotParam::ARM_TWO_LENGTH:
			armTwoLength = value;
			return true;
		case RobotParam::MOVABLE_Z_DISTANCE:
			movableZDistance = value;
			return true;
		case RobotParam::GRIPPER_HEIGHT:
			gripperHeight = value;
			return true;
		default:
			return false;
		}
	}

	void Parameters::changeVelocity(float value)
	{
		value = constrain(value * 17.f, 0.0, 1700);
		DebugPrint("Velocity steps: %u -> %.0f\n", targetVelocitySteps, value);
		targetVelocitySteps = static_cast<uint16_t>(value);
		servoOneVelocity = 2 * targetVelocitySteps;
		updateMotionDistances();
	}

	void Parameters::changeAcceleration(float value)
	{
		value = constrain(value * 2.54f, 0, 254);
		DebugPrint("Acceleration: %u -> %.0f\n", targetAcceleration, value);
		if (value == 0)
		{
			targetAcceleration = 254;
			servoOneAcceleration = 254;
		}
		else
		{
			targetAcceleration = static_cast<uint16_t>(value);
			servoOneAcceleration = 2 * targetAcceleration;
		}
		updateMotionDistances();
		luke.updateAcceleration();
	}

	void Parameters::updateParameters(RobotParam parameter, float newValue)
	{
		if (updateGeometry(parameter, newValue)) return;
		switch (parameter)
		{
		case RobotParam::DC_SPEED_FACTOR:
			newValue = constrain(newValue / 100.f, 0.0, 1.f);
			DebugPrint("DC speed factor: %.2f -> %.2f\n", dcSpeedFactor, newValue);
			dcSpeedFactor = newValue;
			luke.updateDCSpeed();
			break;
		case RobotParam::LIMIT_TORQUE_THRESHOLD:
			limitTorqueThreshold = static_cast<uint16_t>(constrain(newValue * 40.95f, 0.0, 1000));
			break;
		case RobotParam::TARGET_VELOCITY_STEPS:
			changeVelocity(newValue);
			break;
		case RobotParam::TARGET_ACCELERATION:
			changeAcceleration(newValue);
			break;
		case RobotParam::TARGET_TORQUE:
			targetTorque = static_cast<uint16_t>(constrain(newValue * 40.95f, 0.0, 1000));
			break;
		default:
			break;
		}
	}

} // namespace lukeRobot
