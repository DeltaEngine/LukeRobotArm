#include "Luke.h"

namespace lukeRobot
{
	static MotionResult parameterError(int code, const char *error)
	{
		MotionResult result;
		result.code = code;
		snprintf(result.error, sizeof(result.error), "%s", error);
		return result;
	}

	bool Luke::parameterSnapshot(JsonObject object)
	{
		if (!initialized() || !_motionMutex) return false;
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		parameters.writeJson(object);
		writeJointLimits(object["jointLimits"].to<JsonObject>());
		xSemaphoreGive(_motionMutex);
		return true;
	}

	MotionResult Luke::configureIdleParameters(JsonObjectConst object)
	{
		MotionResult result;
		Parameters next = parameters;
		String error;
		if (!next.applyJson(object, error)) return parameterError(400, error.c_str());
		if (!next.saveParameters())
			return parameterError(500, "Failed to save parameters; active settings unchanged");
		bool accelerationChanged = parameters.targetAcceleration != next.targetAcceleration;
		parameters = next;
		updateDCSpeed();
		if (accelerationChanged && !_servo.updateAcceleration())
		{
			snprintf(lastError, sizeof(lastError), "%s", _servo.getLastError());
			ledStrip(255, 0, 0, LEDMode::BLINK);
			return parameterError(500, "Parameters saved, but motor acceleration update failed");
		}
		return result;
	}

	MotionResult Luke::configureParameters(JsonObjectConst object)
	{
		MotionResult result;
		if (!initialized() || !_motionMutex)
		{
			result.code = 409;
			strcpy(result.error, "Robot must finish initializing before changing parameters");
			return result;
		}
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		if (_motions.count || _dcMotor.isDcMoving || _motorMovingMask)
		{
			result.code = 409;
			strcpy(result.error, "Robot must be idle with no queued motions");
		}
		else
			result = configureIdleParameters(object);
		xSemaphoreGive(_motionMutex);
		return result;
	}
} // namespace lukeRobot
