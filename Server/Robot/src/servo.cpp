#include "debug.h"
#include "servo.h"
#include "parameterConfig.h"
#include <esp_attr.h>
#include <algorithm>
namespace lukeRobot
{
	using namespace Constants;
	Servo::Servo(Parameters *params) : _params(params) {}

	// The base servo turns twice in the range of the base, so each reading fits two angles, 180 degrees
	// apart. This memory survives a crash, but not a power cut and not always an update.
	struct BaseRecord
	{
		uint32_t magic;
		int position, target;
		uint32_t check;
	};
	RTC_NOINIT_ATTR static BaseRecord baseRecord;
	static constexpr uint32_t BaseMagic = 0x4C554B45;
	static constexpr int HalfTurn = 2048;

	static uint32_t baseCheck()
	{
		return BaseMagic ^ uint32_t(baseRecord.position) ^ (uint32_t(baseRecord.target) << 16);
	}

	static bool baseRecordValid()
	{
		return baseRecord.magic == BaseMagic && baseRecord.check == baseCheck();
	}

	static void writeBaseRecord(int position, int target)
	{
		baseRecord.magic = 0;
		baseRecord.position = position;
		baseRecord.target = target;
		baseRecord.check = baseCheck();
		baseRecord.magic = BaseMagic;
	}

	void Servo::rememberBase(float position)
	{
		if (!baseKnown) return;
		baseNow = position;
		writeBaseRecord(lroundf(position), baseRecordValid() ? baseRecord.target : lroundf(position));
	}

	void Servo::rememberBaseTarget(int target)
	{
		if (baseKnown && std::isfinite(baseNow)) writeBaseRecord(lroundf(baseNow), target);
	}

	bool Servo::storeBase()
	{
		if (!baseKnown || !std::isfinite(baseNow)) return false;
		_preferences.begin("lukeStorage", false);
		_baseStored = _preferences.putInt("baseAt", lroundf(baseNow)) > 0;
		_preferences.end();
		return _baseStored;
	}

	void Servo::forgetStoredBase()
	{
		if (!_baseStored) return;
		_preferences.begin("lukeStorage", false);
		_preferences.remove("baseAt");
		_preferences.end();
		_baseStored = false;
	}

	float Servo::basePosition(float reading)
	{
		if (!std::isfinite(_baseReading))
			_baseRight = reading <= HalfTurn;
		else if (reading - _baseReading < -HalfTurn)
			_baseRight = true;
		else if (reading - _baseReading > HalfTurn)
			_baseRight = false;
		_baseReading = reading;
		return reading / 2 + (_baseRight ? HalfTurn : 0);
	}

	// Decides between the two angles without moving. Only certain when exactly one fits the record.
	bool Servo::recoverBase()
	{
		const auto reason = esp_reset_reason();
		_preferences.begin("lukeStorage", false);
		_baseStored = _preferences.isKey("baseAt");
		const int stored = _baseStored ? _preferences.getInt("baseAt", 0) : 0;
		_preferences.end();
		int lowest = 1, highest = 0;
		if (baseRecordValid() && (reason == ESP_RST_SW || reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT ||
				reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT))
		{
			lowest = std::min(baseRecord.position, baseRecord.target) - 500;
			highest = std::max(baseRecord.position, baseRecord.target) + 500;
		}
		else if (_baseStored && reason == ESP_RST_SW)
		{
			lowest = stored - 100;
			highest = stored + 100;
		}
		baseRecord.magic = 0;
		const byte id = servoInfo[BASE_SERVO_INDEX].servoId;
		const uint32_t started = millis();
		for (unsigned still = 0; calibServos && lowest <= highest && still < 3 && millis() - started < 5000; delay(20))
			still = servos.isMoving(id) ? 0 : still + 1;
		const float reading = calibServos && lowest <= highest ? readPosition(id) : NAN;
		const float left = reading / 2, right = left + HalfTurn;
		const bool leftFits = left >= lowest && left <= highest, rightFits = right >= lowest && right <= highest;
		if (std::isfinite(reading) && leftFits != rightFits)
		{
			_baseRight = rightFits;
			_baseReading = reading;
			baseKnown = true;
			rememberBase(rightFits ? right : left);
		}
		forgetStoredBase();
		return baseKnown;
	}

	bool Servo::begin()
	{
		_error[0] = 0;
		numberOfServos = 0;
		if (!Servo::serial2Setup()) return false;
		for (unsigned index = 0; index < MAX_NUMBER_OF_SERVOS; ++index)
		{
			servoInfo[index].servoId = index + 1;
			for (int attempt = 0; attempt < 3; ++attempt)
			{
				detected[index] = servos.ping(servoInfo[index].servoId);
				delay(SERVO_REGISTER_DELAY_MS);
				if (detected[index])
				{
					++numberOfServos;
					loadServoCalibration(index);
					break;
				}
			}
		}
		return detected[BASE_SERVO_INDEX] && detected[ARM_SERVO_INDEX];
	}

	bool Servo::loadServoCalibration(unsigned index)
	{
		auto &servo = servoInfo[index];
		if (!servos.setTargetAcceleration(
					servo.servoId, index == BASE_SERVO_INDEX ? _params->servoOneAcceleration : _params->targetAcceleration))
			return false;
		delay(SERVO_REGISTER_DELAY_MS);
		if (!calibServos && index != 4) return true;
		servo.minPosition = SERVO_CALIBRATION_CONST;
		_preferences.begin("lukeStorage", false);
		servo.maxPosition =
			_preferences.getInt(("maxPos" + String(servo.servoId)).c_str(), SERVO_RANGE);
		servo.centerPosition = (servo.maxPosition + servo.minPosition) / 2;
		_preferences.end();
		if (index == BASE_SERVO_INDEX) servo.centerPosition += SERVO_CALIBRATION_CONST * 2;
		return true;
	}

	GripperType Servo::identifyGripper()
	{
		numberOfServos = (detected[BASE_SERVO_INDEX] ? 1 : 0) + (detected[ARM_SERVO_INDEX] ? 1 : 0);
		for (byte index = 2; index < MAX_NUMBER_OF_SERVOS; ++index)
		{
			detected[index] = false;
			for (int attempt = 0; attempt < 3; ++attempt)
			{
				detected[index] = servos.ping(servoInfo[index].servoId);
				delay(SERVO_REGISTER_DELAY_MS);
				if (detected[index])
				{
					++numberOfServos;
					loadServoCalibration(index);
					break;
				}
			}
		}
		if (!detected[2] && !detected[3] && !detected[4] && detected[5]) return GripperType::ZERO_DOF;
		if (detected[2] && !detected[3] && !detected[4] && detected[5]) return GripperType::ONE_DOF;
		if (detected[2] && detected[3] && detected[4] && detected[5]) return GripperType::THREE_DOF;
		return GripperType::NO_GRIPPER;
	}

	bool Servo::serial2Setup()
	{
		Serial2.begin(
			1000000, SERIAL_8N1, Pins::SERIAL_BUS_CTRL_RX, Pins::SERIAL_BUS_CTRL_TX, false, 4096);
		if (!servos.init(Pins::SERIAL_BUS_CTRL_DIR, &Serial2))
		{
			return false;
		}
		return true;
	}

	float Servo::readPosition(byte id)
	{
		const int position = servos.getCurrentPosition(id);
		return servos.getLastError()[0] ? NAN : float(position);
	}

	bool Servo::calibrateServos()
	{
		_error[0] = 0;
		_preferences.begin("lukeStorage", false);
		constexpr uint8_t calibrationOrder[] = {
			BASE_SERVO_INDEX, GRIP_INDEX, WRIST_ROLL_INDEX, WRIST_YAW_INDEX, WRIST_PITCH_INDEX, ARM_SERVO_INDEX
		};
		for (const auto index : calibrationOrder)
		{
			if (detected[index] && !calibrateServo(index))
			{
				stopFailedServo(servoInfo[index].servoId);
				_preferences.end();
				return false;
			}
		}
		_preferences.putBool("calibServos", true);
		calibServos = baseKnown = true;
		_preferences.end();
		return true;
	}

	bool Servo::calibrateGripper()
	{
		_error[0] = 0;
		_preferences.begin("lukeStorage", false);
		constexpr uint8_t calibrationOrder[] = {GRIP_INDEX, WRIST_ROLL_INDEX, WRIST_YAW_INDEX, WRIST_PITCH_INDEX};
		for (const auto index : calibrationOrder)
		{
			if (detected[index] && !calibrateServo(index))
			{
				stopFailedServo(servoInfo[index].servoId);
				_preferences.end();
				return false;
			}
		}
		_preferences.end();
		return true;
	}

	bool Servo::configureBaseRange()
	{
		bool success = true;
		success = servos.setMinimumAngle(servoInfo[BASE_SERVO_INDEX].servoId, 0);
		delay(SERVO_REGISTER_DELAY_MS);
		success = success && servos.setMaximumAngle(servoInfo[BASE_SERVO_INDEX].servoId, 0);
		delay(SERVO_REGISTER_DELAY_MS);
		success = success && servos.setAngularResolution(servoInfo[BASE_SERVO_INDEX].servoId, 2);
		delay(SERVO_REGISTER_DELAY_MS);
		return success;
	}

	bool Servo::configureCalibration(unsigned index)
	{
		const byte id = servoInfo[index].servoId;
		bool s = true;
		s = servos.setResponseStatusLevel(id, true); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setWriteLocked(id, false); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setResponseDelay(id, SERVO_RESPONSE_DELAY); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setMaximumTemperature(id, MAX_SERVO_TEMP_CELSIUS);
		delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setTorqueProtection(id, PROTECTION_TORQUE_LIMIT);
		delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setTorqueLimit(id, _params->limitTorqueThreshold);
		delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setPositionOffset(id, 0, false); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setOverloadTorque(id, OVERLOAD_TORQUE_LIMIT); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setTorqueProtectionTime(id, OVERLOAD_PROTECT_TIME);
		delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setOvercurrentTime(id, OVER_CURRENT_TIME); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setClockwiseDeadBand(id, DEAD_BAND); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setCounterclockwiseDeadBand(id, DEAD_BAND); delay(SERVO_REGISTER_DELAY_MS);
		if(index == BASE_SERVO_INDEX) s = s && configureBaseRange();
		if(index == WRIST_ROLL_INDEX) s = s && servos.setTorqueLimit(id, 75);
		if(index == WRIST_YAW_INDEX) s = s && servos.setTorqueLimit(id, 75);
		if(index == GRIP_INDEX) s = s && servos.setTorqueLimit(id, 150);
		delay(SERVO_REGISTER_DELAY_MS);
		return s;
	}

	bool Servo::applyCalibrationOffset(unsigned index)
	{
		bool s;
		auto &servo = servoInfo[index];
		servo.offset =
			servo.minPosition < HALF_SERVO_RANGE ? servo.minPosition : HALF_SERVO_RANGE + (SERVO_RANGE - servo.minPosition);
		auto acceleration = index == BASE_SERVO_INDEX ? _params->servoOneAcceleration : _params->targetAcceleration;
		s = servos.setTargetVelocity(servo.servoId, 0); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setTorqueEnabled(servo.servoId, false); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setPositionOffset(servo.servoId, servo.offset, false); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setTorqueLimit(servo.servoId, _params->targetTorque); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setMode(servo.servoId, STSMode::POSITION); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setTargetAcceleration(servo.servoId, acceleration); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setTorqueEnabled(servo.servoId, true); delay(SERVO_REGISTER_DELAY_MS);
		return s;
	}

	bool Servo::calibrateOffsetedHome(unsigned index)
	{
		auto &servo = servoInfo[index];
		servo.maxPosition = servo.maxPosition > servo.minPosition
			? servo.maxPosition - servo.minPosition - SERVO_CALIBRATION_CONST
			: SERVO_RANGE - servo.minPosition + servo.maxPosition - SERVO_CALIBRATION_CONST * 2;
		_preferences.putInt(("maxPos" + String(servo.servoId)).c_str(), servo.maxPosition);
		servo.minPosition = SERVO_CALIBRATION_CONST;
		if (index == WRIST_PITCH_INDEX)
		{
			if (!moveJoint(servo.servoId, Constants::SERVO_4_HOME_POSITION, _params->targetVelocitySteps))
				return false;
		}
		else
		{
			if (!moveJoint(servo.servoId, servo.minPosition, _params->targetVelocitySteps)) return false;
			delay(50);
			if (!waitForServotoStop(servo.servoId)) return false;
			servo.centerPosition = (servo.maxPosition + servo.minPosition) / 2;
		}
		return true;
	}

	bool Servo::calibrateCenteredHome(unsigned index)
	{
		auto &servo = servoInfo[index];
		if (index == BASE_SERVO_INDEX && !configureBaseRange()) return false;
		const int span = abs(servo.maxPosition - servo.minPosition);
		servo.maxPosition = (index == BASE_SERVO_INDEX || span <= HALF_SERVO_RANGE ? SERVO_RANGE - span : span) -
			SERVO_CALIBRATION_CONST;
		servo.minPosition = SERVO_CALIBRATION_CONST;
		servo.centerPosition = (servo.maxPosition + servo.minPosition) / 2;
		if (index == BASE_SERVO_INDEX) servo.centerPosition += SERVO_CALIBRATION_CONST * 2;
		_preferences.putInt(("maxPos" + String(servo.servoId)).c_str(), servo.maxPosition);
		if (index == ARM_SERVO_INDEX)
		{
			servos.setPositionProportionalGain(servo.servoId, 20); delay(SERVO_REGISTER_DELAY_MS);
			servos.setPositionDerivativeGain(servo.servoId, 8); delay(SERVO_REGISTER_DELAY_MS);
		}
		if (!moveJoint(servo.servoId, servo.centerPosition, _params->targetVelocitySteps))
			return false;
		delay(50);
		if (!waitForServotoStop(servo.servoId)) return false;
		return true;
	}

	bool Servo::calibrateServo(unsigned index)
	{
		auto &servo = servoInfo[index];
		unsigned int tries = 0;
		DebugPrint("Feetech calibrate id %u\n", servo.servoId);
		configureCalibration(index);
		servos.setTargetVelocity(servo.servoId, 0); delay(SERVO_REGISTER_DELAY_MS);
		servos.setMode(servo.servoId, STSMode::VELOCITY); delay(SERVO_REGISTER_DELAY_MS);
		if (!mayMove()) return false;
		servos.setTargetVelocity(servo.servoId, CALIBRATION_SPEED_STEPS);
		delay(200);
		if (!waitForServotoStop(servo.servoId)) return false;
		do{
			delay(SERVO_REGISTER_DELAY_MS);
			servo.maxPosition = servos.getCurrentPosition(servo.servoId);
		}while(servo.maxPosition == 0 || ++tries < 3);
		if (!mayMove()) return false;
		servos.setTargetVelocity(servo.servoId, -CALIBRATION_SPEED_STEPS);
		delay(SERVO_REGISTER_DELAY_MS);
		delay(200);
		if (!waitForServotoStop(servo.servoId)) return false;
		do{
			delay(SERVO_REGISTER_DELAY_MS);
		servo.minPosition = servos.getCurrentPosition(servo.servoId);
		}while(servo.minPosition == 0 || ++tries < 3);
		if (!applyCalibrationOffset(index)) return false;
		if (index == WRIST_PITCH_INDEX || index == GRIP_INDEX)
		{
			if (!calibrateOffsetedHome(index)) return false;
		}
		else if ((index <= 2 || index == 4) && !calibrateCenteredHome(index))
			return false;
		if (!waitForServotoStop(servo.servoId)) return false;
		servos.setWriteLocked(servo.servoId, true); delay(SERVO_REGISTER_DELAY_MS);
		return true;
	}

	bool Servo::foldArmForHoming()
	{
		const int folded =
			constrain((int)lroundf(servoInfo[ARM_SERVO_INDEX].centerPosition - 120.f * DEGREE_TO_STS_SCALE),
				(int)servoInfo[ARM_SERVO_INDEX].minPosition, (int)servoInfo[ARM_SERVO_INDEX].maxPosition);
		if (!moveJoint(servoInfo[ARM_SERVO_INDEX].servoId, folded)) return false;
		return waitForServotoStop(servoInfo[ARM_SERVO_INDEX].servoId);
	}

	bool Servo::prepareWristBaseHoming()
	{
		if (detected[ARM_SERVO_INDEX] && !foldArmForHoming()) return false;
		if (_params->gripper == Constants::GripperType::ONE_DOF)
		{
			if (!moveJoint(servoInfo[WRIST_ROLL_INDEX].servoId,
				servoInfo[WRIST_ROLL_INDEX].centerPosition, _params->targetVelocitySteps))
				return false;
			if (!waitForServotoStop(servoInfo[WRIST_ROLL_INDEX].servoId)) return false;
		}
		else if (_params->gripper == Constants::GripperType::THREE_DOF)
		{
			byte ids[] = {servoInfo[WRIST_ROLL_INDEX].servoId,
				servoInfo[WRIST_PITCH_INDEX].servoId, servoInfo[WRIST_YAW_INDEX].servoId};
			int positions[] = {servoInfo[WRIST_ROLL_INDEX].centerPosition,
				Constants::SERVO_4_HOME_POSITION, servoInfo[WRIST_YAW_INDEX].centerPosition};
			int speeds[] = {_params->targetVelocitySteps, _params->targetVelocitySteps, _params->targetVelocitySteps};
			if (!moveJoints(3, ids, positions, speeds)) return false;
			if (!waitForServotoStop(servoInfo[WRIST_ROLL_INDEX].servoId) &&
					!waitForServotoStop(servoInfo[WRIST_PITCH_INDEX].servoId) &&
					!waitForServotoStop(servoInfo[WRIST_YAW_INDEX].servoId))
				return false;
		}
		if (!prepareGripHoming()) return false;
		return true;
	}

	// The column goes down to its end stop. Three wrist axes tilt the gripper away, all others must stay open:
	// closed jaws reach further down and hit the table.
	bool Servo::prepareGripHoming()
	{
		if (_params->gripper != Constants::GripperType::NO_GRIPPER)
		{
			const int open = std::min(2500, int(servoInfo[GRIP_INDEX].maxPosition) - SERVO_CALIBRATION_CONST);
			const int gripPosition = _params->gripper == Constants::GripperType::THREE_DOF ? 15 : open;
			if (!moveJoint(
						servoInfo[GRIP_INDEX].servoId, gripPosition, _params->targetVelocitySteps))
				return false;
			if (!waitForServotoStop(servoInfo[GRIP_INDEX].servoId)) return false;
		}
		return true;
	}

	bool Servo::homeBaseServo()
	{
		bool s = true;
		_error[0] = 0;
		const auto baseId = servoInfo[BASE_SERVO_INDEX].servoId;
		if (baseKnown) return true;
		slow = esp_reset_reason() != ESP_RST_POWERON;
		if (!prepareWristBaseHoming()) return stopFailedServo(baseId);
		s = s && servos.setTorqueLimit(baseId, _params->limitTorqueThreshold);
		s = s && servos.setTargetVelocity(baseId, 0);
		s = s && servos.setMode(baseId, STSMode::VELOCITY); delay(SERVO_REGISTER_DELAY_MS);
		s = s && mayMove() && servos.setTargetVelocity(baseId, slow ? -SLOW_SPEED_STEPS : -CALIBRATION_SPEED_STEPS);
		if(!s) return stopFailedServo(baseId);
		delay(50);
		if (!waitForServotoStop(baseId)) return false;
		if (!mayMove()) return false;
		servos.setTargetVelocity(baseId, slow ? SLOW_SPEED_STEPS : _params->servoOneVelocity);
		delay(100);
		s = s && servos.setTargetVelocity(baseId, 0);
		s = s && servos.setTorqueEnabled(baseId, false);
		s = s && servos.setMode(baseId, STSMode::POSITION); delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setTorqueEnabled(baseId, true);
		s = s && servos.setTargetAcceleration(baseId, _params->servoOneAcceleration);
		delay(SERVO_REGISTER_DELAY_MS);
		s = s && servos.setTorqueLimit(baseId, _params->targetTorque);
		s = s && moveJoint(baseId, servoInfo[BASE_SERVO_INDEX].centerPosition,
			_params->servoOneVelocity);
		s = s && moveJoint(servoInfo[ARM_SERVO_INDEX].servoId, servoInfo[ARM_SERVO_INDEX].centerPosition, _params->targetVelocitySteps);
		if(!s) return stopFailedServo(baseId);
		delay(50);
		if (!waitForServotoStop(baseId)) return false;
		baseKnown = true;
		return true;
	}

	// Works while turning (speed 0) and while going to a position (the position is here).
	void Servo::haltAll(bool withBase)
	{
		for (int attempt = 0; attempt < 3; ++attempt)
		{
			for (unsigned index = 0; index < MAX_NUMBER_OF_SERVOS; ++index)
			{
				const byte id = index + 1;
				if (!detected[index] || (index == BASE_SERVO_INDEX && !withBase)) continue;
				const float position = index == BASE_SERVO_INDEX ? NAN : readPosition(id);
				if (std::isfinite(position))
				{
					servos.setTargetPosition(id, lroundf(position), 0);
					continue;
				}
				// The base shows the same reading twice in its range, so its position cannot be held here.
				servos.setTargetVelocity(id, 0);
				servos.setTorqueEnabled(id, false);
				if (index != BASE_SERVO_INDEX) continue;
				baseKnown = false;
				baseRecord.magic = 0;
			}
			delay(20);
		}
	}

	bool Servo::mayMove()
	{
		if (!stopped.load()) return true;
		haltAll(!baseKnown);
		snprintf(_error, sizeof(_error), "Stopped");
		return false;
	}

	bool Servo::moveJoint(byte id, int position, int speed)
	{
		_error[0] = 0;
		if (id < 1 || id > MAX_NUMBER_OF_SERVOS)
		{
			snprintf(_error, sizeof(_error), "Luke servo ID %u outside 1..6", unsigned(id));
			return false;
		}
		if (!mayMove()) return false;
		if (speed == -1)
			speed = (id == 1) ? _params->servoOneVelocity :  _params->targetVelocitySteps;
		if (slow) speed = std::min(speed, SLOW_SPEED_STEPS);
		delay(10);
		servos.setTargetPosition(id, position, speed);
		servoInfo[id - 1].currentPosition = position;
		return true;
	}

	bool Servo::moveJoints(byte numberofServos, byte id[], int position[], int speed[])
	{
		_error[0] = 0;
		if (!id || numberofServos > MAX_NUMBER_OF_SERVOS)
		{
			snprintf(_error, sizeof(_error), "Luke requires an array of 1..6 servo IDs");
			return false;
		}
		for (unsigned index = 0; index < numberofServos; ++index)
			if (id[index] < 1 || id[index] > MAX_NUMBER_OF_SERVOS)
			{
				snprintf(_error, sizeof(_error), "Luke servo ID %u outside 1..6", unsigned(id[index]));
				return false;
			}
		if (slow)
			for (unsigned index = 0; index < numberofServos; ++index) speed[index] = std::min(speed[index], SLOW_SPEED_STEPS);
		if (!mayMove()) return false;
		if (!servos.setTargetPositions(numberofServos, id, position, speed)) return false;
		for (int index = 0; index < numberofServos; index++)
		{
			servoInfo[id[index] - 1].currentPosition = position[index];
		}
		return true;
	}

	bool Servo::waitForServotoStop(byte id)
	{
		const uint32_t start = millis();
		unsigned still = 0;
		delay(50);
		while (millis() - start < 30000)
		{
			if (!mayMove()) return false;
			const bool moving = servos.isMoving(id);
			if (moving)
				still = 0;
			else if (++still >= 3)
			{
				still = 0;
				return true;
			}
			delay(SERVO_INSTRUCTION_DELAY);
		}
		DebugPrint("Feetech id %u did not stop\n", id);
		snprintf(
			_error, sizeof(_error), "Feetech servo %u did not stop within 30 seconds", unsigned(id));
		servos.setMode(id, STSMode::VELOCITY); delay(SERVO_REGISTER_DELAY_MS);
		servos.setTargetVelocity(id, 0);
		servos.setMode(id, STSMode::POSITION); delay(SERVO_REGISTER_DELAY_MS);
		int acceleration = id == 1 ? _params->servoOneAcceleration : _params->targetAcceleration;
		servos.setTargetAcceleration(id, acceleration); delay(SERVO_REGISTER_DELAY_MS);
		return false;
	}

	bool Servo::stopFailedServo(byte id)
	{
		if (!_error[0]) snprintf(_error, sizeof(_error), "%s", servos.getLastError());
		servos.setTargetVelocity(id, 0);
		servos.setWriteLocked(id, true); delay(SERVO_REGISTER_DELAY_MS);
		DebugPrint("Feetech id %u stopped and write locked\n", id);
		return false;
	}

	bool Servo::updateAcceleration()
	{
		_error[0] = 0;
		for (int index = 0; index < MAX_NUMBER_OF_SERVOS; ++index)
		{
			if (!detected[index]) continue;
			if (!servos.setTargetAcceleration(servoInfo[index].servoId,
						index == BASE_SERVO_INDEX ? _params->servoOneAcceleration : _params->targetAcceleration))
				return false;
			delay(SERVO_REGISTER_DELAY_MS);
		}
		return true;
	}
} // namespace lukeRobot
