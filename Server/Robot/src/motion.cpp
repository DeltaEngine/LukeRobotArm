#include "debug.h"
#include "Luke.h"
#include <algorithm>
namespace lukeRobot
{
	static bool rejectCommand(char *error, size_t size, const char *reason)
	{
		snprintf(error, size, "%s", reason);
		return false;
	}

	static bool hasJogRate(const Command &c)
	{
		return c.x != 0.0f || c.y != 0.0f || c.z != 0.0f ||
		c.angles[0] != 0.0f || c.angles[1] != 0.0f || c.angles[2] != 0.0f ||
		c.angles[3] != 0.0f || c.angles[4] != 0.0f || c.percent != 0.0f;
	}

	// Takes no lock and touches no motor, so it works in every state; the motion task halts the motors.
	void Luke::stop()
	{
		_stopPending.store(true);
		_servo.stopped.store(true);
	}

	// The client is gone: halts the arm and forgets what waits. Unlike after stop() the next client can move at once.
	void Luke::cancel()
	{
		if (!_motionMutex) return;
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		if (_motions.count) _cancelPending = true;
		while (_motions.count) finishMotion(MotionState::Cancelled, "The client disconnected or gave no sign of life");
		xSemaphoreGive(_motionMutex);
	}

	// Without the gripper: it may report moving for as long as it holds something.
	bool Luke::moving()
	{
		if (_busy.load()) return true;
		if (!initialized()) return false;
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		const bool result = (_motions.count && _motions.items[0].result.state != MotionState::Failed) ||
			_dcMotor.isDcMoving || (_motorMovingMask & 31) || _haltMask;
		xSemaphoreGive(_motionMutex);
		return result;
	}

	MotionResult Luke::release()
	{
		MotionResult result;
		if (!needsRelease() || !_motionMutex) return result;
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		if (_updating.load())
		{
			result.code = 409;
			strcpy(result.error, "An update is running");
			xSemaphoreGive(_motionMutex);
			return result;
		}
		_servo.stopped.store(false);
		_servo.forgetStoredBase();
		if (initialized())
		{
			lastError[0] = 0;
			_replacePending = true;
			ledStrip(255, 255, 255);
			if (_dcMotor.stalled)
			{
				while (_motions.count) finishMotion(MotionState::Cancelled, "Released");
				_busy.store(true);
				_initialized.store(false);
				_homeColumnPending.store(true);
			}
		}
		xSemaphoreGive(_motionMutex);
		return result;
	}

	// Halts, forgets all motions and takes back a stop or an error. An error that is still there comes back at once.
	void Luke::resetError()
	{
		cancel();
		release();
		if (!_motionMutex || !initialized() || stopped()) return;
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		lastError[0] = 0;
		_replacePending = true;
		ledStrip(255, 255, 255);
		xSemaphoreGive(_motionMutex);
	}

	MotionResult Luke::execute(const Motion &motion, MotionMode mode)
	{
		MotionResult result;
		if (!_motionMutex || !_positionMutex)
		{
			result.code = 400;
			strcpy(result.error, "Failed to allocate motion synchronization");
			return result;
		}
		Waiter waiter{nullptr, {}};
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		if (stopped() || _stopPending.load())
		{
			result.code = 409;
			strcpy(result.error, "Stopped; POST /release before moving");
		}
		else if (mode == MotionMode::Resume)
			result = resumeMotion(motion);
		else if (motion.count == 1 && motion.commands[0].type == CommandType::Gamepad &&
			validateSubmission(motion, MotionMode::Replace, result))
		{
			const bool runningGamepad = _motions.count > 0 &&
				_motions.items[0].result.state != MotionState::Failed &&
				_motions.items[0].motion.commands[_motions.items[0].command_index].type == CommandType::Gamepad;
			_jogRate = motion.commands[0];
			if (runningGamepad)
			{
				_lastJogMs = _lastMotionIssuedAt = millis();
				result = _motions.items[0].result;
			}
			else if (hasJogRate(_jogRate))
			{
				result = queueMotion(motion, MotionMode::Replace, waiter);
				_lastJogMs = millis();
			}
			else
				result.code = 200;
		}
		else if (validateSubmission(motion, mode, result))
			result = queueMotion(motion, mode, waiter);
		xSemaphoreGive(_motionMutex);
		if (waiter.signal)
		{
			if (result.code == 200)
			{
				xSemaphoreTake(waiter.signal, portMAX_DELAY);
				result = waiter.result;
			}
			vSemaphoreDelete(waiter.signal);
		}
		return result;
	}

	MotionResult Luke::resumeMotion(const Motion &motion)
	{
		MotionResult result;
		if (!initialized() || motion.count || !_motions.count ||
			_motions.items[0].result.state != MotionState::Failed)
		{
			result.code = 409;
			strcpy(result.error, "Resume requires a failed motion and no new commands");
			return result;
		}
		auto &item = _motions.items[0];
		Motion remaining;
		strcpy(remaining.description, item.motion.description);
		for (unsigned index = item.command_index; index < item.motion.count; ++index)
			remaining.commands[remaining.count++] = item.motion.commands[index];
		if (!validateMotion(remaining, result.error, sizeof(result.error), false))
		{
			result.code = 400;
			return result;
		}
		item.result.state = MotionState::Queued;
		item.result.code = 200;
		item.result.error[0] = 0;
		_replacePending = true;
		lastError[0] = 0;
		_lastMotionIssuedAt = millis();
		_hasMotion = true;
		ledStrip(255, 255, 255);
		return item.result;
	}

	bool Luke::validateSubmission(const Motion &motion, MotionMode mode, MotionResult &result)
	{
		if (!initialized() ||
			!validateMotion(motion, result.error, sizeof(result.error), mode != MotionMode::Replace))
		{
			result.code = 400;
			if (!result.error[0])
				snprintf(result.error, sizeof(result.error), "%s",
					lastError[0] ? lastError : "Robot is initializing");
			return false;
		}
		if (mode != MotionMode::Replace && lastError[0])
		{
			result.code = 409;
			snprintf(result.error, sizeof(result.error), "%s; use replace to retry", lastError);
			return false;
		}
		if (mode == MotionMode::Wait && xTaskGetCurrentTaskHandle() == _lukeTaskHandle)
		{
			result.code = 409;
			strcpy(result.error, "Motion worker cannot wait on itself");
			return false;
		}
		return true;
	}

	MotionResult Luke::queueMotion(const Motion &motion, MotionMode mode, Waiter &waiter)
	{
		MotionResult result;
		if (mode == MotionMode::Wait)
		{
			waiter.signal = xSemaphoreCreateBinary();
			if (!waiter.signal)
			{
				result.code = 409;
				strcpy(result.error, "Unable to allocate completion signal");
				return result;
			}
		}
		if (mode == MotionMode::Replace)
		{
			while (_motions.count) finishMotion(MotionState::Cancelled, "Replaced by a new motion");
			_replacePending = true;
			lastError[0] = 0;
			ledStrip(255, 255, 255);
		}
		if (!_motions.push(motion, waiter.signal ? &waiter : nullptr, millis()))
		{
			result.code = 409;
			strcpy(result.error, "Motion queue is full (16 motions)");
			return result;
		}
		const auto &accepted = _motions.items[_motions.count - 1];
		_hasMotion = true;
		_lastMotionIssuedAt = accepted.issued_at_ms;
		return accepted.result;
	}

	bool Luke::checkServo(unsigned index, bool measured, char *error, size_t size)
	{
		if (_motorErrors[index][0]) return rejectCommand(error, size, _motorErrors[index]);
		if (measured ? !std::isfinite(_measured[index]) : !isMotorDetected(index + 1))
		{
			snprintf(error, size, measured ? "%s motor did not respond" : "%s motor is not responding",
				motorName(index + 1));
			return false;
		}
		if (_motorTemperatures[index] >= Constants::MAX_SERVO_TEMP_CELSIUS)
		{
			snprintf(error, size, "%s motor temperature is %u C", motorName(index + 1),
				_motorTemperatures[index]);
			return false;
		}
		return true;
	}

	bool Luke::columnAvailable(bool includePending) const
	{
		return _dcMotor.pidEnable ||
			(!includePending && _dcMotor.faulted && digitalRead(Constants::Pins::MOTOR_FAULT) == HIGH);
	}

	bool Luke::validateMotion(const Motion &motion, char *error, size_t size, bool includePending)
	{
		if (!motion.count || motion.count > Motion::MaxCommands)
			return rejectCommand(error, size, "Motion requires 1 to 16 commands");
		JointParameters joints{};
		joints.thetaOne =
			(_servo.servoInfo[0].centerPosition - _measured[0]) / Constants::DEGREE_TO_STS_SCALE;
		joints.thetaTwo =
			(_servo.servoInfo[1].centerPosition - _measured[1]) / Constants::DEGREE_TO_STS_SCALE;
		joints.displacementZ = _dcMotor.leadScrewDisplacement;
		auto pose = _measuredCartesian;
		if (includePending)
			for (unsigned index = 0; index < _motions.count; ++index)
				for (unsigned command = _motions.items[index].command_index;
					command < _motions.items[index].motion.count; ++command)
					if (!validateCommand(_motions.items[index].motion.commands[command], joints, pose, false,
								includePending, error, size))
						return false;
		for (unsigned index = 0; index < motion.count; ++index)
			if (!validateCommand(
						motion.commands[index], joints, pose, true, includePending, error, size))
				return false;
		return true;
	}

	bool Luke::validateCommand(const Command &command, JointParameters &joints, Coordinates &pose,
		bool checkPath, bool includePending, char *error, size_t size)
	{
		for (unsigned index = 0; index < 6; ++index)
			if (_servo.detected[index] && !checkServo(index, false, error, size)) return false;
		if (!std::isfinite(command.speed) || command.speed < 1 || command.speed > 100)
			return rejectCommand(error, size, "speedPercentage must be 1..100 percent");
		if (command.type == CommandType::Grip)
		{
			if (!isJointAngleValid(6, command.percent) || !std::isfinite(command.torque) ||
				command.torque < 1 || command.torque > 100)
				return rejectCommand(
					error, size, "Grip motor missing, uncalibrated, or percent/torque outside range");
			return true;
		}
		if (command.type == CommandType::Joints)
			return validateJoints(command, joints, pose, includePending, error, size);
		if (command.type == CommandType::Move || command.type == CommandType::Trajectory)
			return validateCartesian(command, joints, pose, checkPath, includePending, error, size);
		if (command.type == CommandType::Gamepad)
		{
			const float axes[] ={command.x, command.y, command.z, command.angles[0], command.angles[1],
				command.angles[2], command.angles[3], command.angles[4], command.percent};
			for (float v : axes)
				if (!std::isfinite(v) || v < -1.0f || v > 1.0f)
					return rejectCommand(error, size, "Gamepad axes must be -1..1");
			if (command.z != 0.0f && (!_dcMotorInitialized || _dcMotor.faulted))
				return rejectCommand(error, size, "Column motor unavailable or faulted");
			return true;
		}
		return rejectCommand(error, size, "Unknown command type");
	}

	bool Luke::validateJoints(const Command &command, JointParameters &joints, Coordinates &pose,
		bool includePending, char *error, size_t size)

	{
		if (command.jointMask > 31 || (!command.jointMask && std::isnan(command.p)))
			return rejectCommand(error, size, "Supply j1..j5 or column displacement p");
		for (unsigned index = 0; index < 5; ++index)
			if ((command.jointMask & (1 << index)) &&
				!isJointAngleValid(index + 1, command.angles[index]))
				return rejectCommand(error, size, "Joint motor missing or angle outside calibrated range");
		if (!std::isnan(command.p) &&
			(!std::isfinite(command.p) || command.p < 0 || command.p > parameters.movableZDistance))
			return rejectCommand(error, size, "Column displacement outside calibrated travel");
		if (std::isfinite(command.p) && !columnAvailable(includePending))
			return rejectCommand(error, size, columnError());
		if (command.jointMask & 1) joints.thetaOne = command.angles[0];
		if (command.jointMask & 2)
		{
			joints.thetaTwo = command.angles[1];
			_armPositive = joints.thetaTwo >= 0.f;
		}
		if (std::isfinite(command.p)) joints.displacementZ = command.p;
		pose = _kinematics.forwardKinematics(joints.thetaOne, joints.thetaTwo, joints.displacementZ);
		return true;
	}

	// The column may rest a fraction of a millimeter beside the ends of its travel.
	float Luke::reachableHeight(float z)
	{
		return std::clamp(z, _kinematics.currentZ(0), _kinematics.currentZ(parameters.movableZDistance));
	}

	bool Luke::isReachable(float x, float y, float z)
	{
		for (bool positive : {true, false})
		{
			const auto joints = _kinematics.solveJoints(x, y, z, positive);
			if (joints.valid && isJointAngleValid(1, joints.thetaOne) && isJointAngleValid(2, joints.thetaTwo)) return true;
		}
		return false;
	}

	// The higher the column, the shorter the reach. On the way the hand is drawn to the edge of the reach at its height,
	// towards the base outside and around the column inside. A way through the column stays out of reach, so does a target.
	Command Luke::pathPoint(const Command &command, const Coordinates &start, float progress)
	{
		auto point = trajectoryTarget(command, start.x, start.y, start.z, progress);
		if (progress >= 1 || isReachable(point.x, point.y, point.z)) return point;
		const float column = _kinematics.solveJoints(point.x, point.y, point.z).displacementZ;
		const auto radius = [&](float bend)
		{
			const auto at = _kinematics.forwardKinematics(0, bend, column);
			return hypotf(at.x, at.y);
		};
		const float wanted = hypotf(point.x, point.y);
		float edge = radius(1);
		if (wanted < edge)
		{
			float fold = 179;
			while (fold > 90 && (!isJointAngleValid(2, fold) || !isJointAngleValid(2, -fold))) --fold;
			edge = radius(fold);
			if (wanted >= edge || wanted * 2 < edge) return point;
		}
		point.x *= edge / wanted;
		point.y *= edge / wanted;
		return point;
	}

	bool Luke::validateCartesian(const Command &command, JointParameters &joints, Coordinates &pose,
		bool checkPath, bool includePending, char *error, size_t size)
	{
		if (!std::isfinite(command.x) || !std::isfinite(command.y) || !std::isfinite(command.z))
			return rejectCommand(error, size, "Cartesian coordinates must be finite millimeters");
		if (!columnAvailable(includePending)) return rejectCommand(error, size, columnError());
		if (command.type == CommandType::Trajectory &&
			(!std::isfinite(command.clearance_z) || command.clearance_z < command.z))
		{
			snprintf(error, size, "clearance_z %g must be at least target z %g", command.clearance_z, command.z);
			return false;
		}
		auto start = pose;
		start.z = reachableHeight(start.z);
		if (command.type == CommandType::Trajectory && isReachable(command.x, command.y, command.z) &&
			!isReachable(command.x, command.y, command.clearance_z))
		{
			float highest = floorf(command.clearance_z);
			while (highest > command.z && !isReachable(command.x, command.y, highest)) --highest;
			snprintf(error, size, "clearance_z %g is out of reach over the target, at most %g works there",
				command.clearance_z, std::max(highest, command.z));
			return false;
		}
		// ponytail: 64 path samples bound cost; executor checks workspace at each target.
		unsigned samples = command.type == CommandType::Trajectory && checkPath ? 64 : 1;
		bool armPositive = _armPositive;
		for (unsigned sample = 1; sample <= samples; ++sample)
		{
			auto point = command.type == CommandType::Trajectory
				? pathPoint(command, start, float(sample) / samples)
				: command;
			const auto wanted = point;
			auto next = _kinematics.inverseKinematics(point.x, point.y, point.z, joints.thetaOne,
				joints.thetaTwo, joints.displacementZ, joints.displacementZ, armPositive);
			if (!next.valid || !isJointAngleValid(1, next.thetaOne) ||
				!isJointAngleValid(2, next.thetaTwo))
				{
					// A refused point comes back as the previous place, which would always be fine.
					point = wanted;
					next = _kinematics.inverseKinematics(point.x, point.y, point.z, joints.thetaOne,
					joints.thetaTwo, joints.displacementZ, joints.displacementZ, !armPositive);
					if (!next.valid || !isJointAngleValid(1, next.thetaOne) ||
					!isJointAngleValid(2, next.thetaTwo))
					return rejectCommand( error, size,
						"Position or trajectory path outside workspace or calibrated joint limits");
					armPositive = !armPositive;
				}
			joints = next;
		}
		pose = {command.x, command.y, command.z};
		return true;
	}

	float Luke::sampleServo(byte id, int &temperature)
	{
		float position = _servo.detected[id - 1] ? _servo.readPosition(id) : NAN;
		if (!std::isfinite(position)) return NAN;
		if (id == 1)
    {
			position = _servo.basePosition(position);
			_servo.rememberBase(position);
    }
		_servo.servoInfo[id - 1].currentPosition = lroundf(position);
		const bool moving = _servo.servos.isMoving(id);
		if (moving) _motorMovingMask |= 1 << (id - 1);
		unsigned count = 0;
		int reading = _servo.servos.getCurrentTemperature(id);
		while(reading >= Constants::MAX_SERVO_TEMP_CELSIUS && ++count < 10)
		{
			delayMicroseconds(50);
			reading = _servo.servos.getCurrentTemperature(id);
		}
    if (reading >= 0) temperature = reading;
		if (id == 6)
		{
			const int load = _servo.servos.getCurrentLoad(id);
			if (load >= 0) _gripLoad = load;
  	}
		return position;
	}

	void Luke::samplePosition()
	{
		float positions[6];
		int temperatures[6];
		char errors[6][128] = {};
		uint8_t available = 0;
		_motorMovingMask = 0;
		for (byte index = 0; index < MAX_NUMBER_OF_SERVOS; ++index)
		{
			if (!_servo.detected[index])
			{
				positions[index] = NAN;
				temperatures[index] = -1;
				continue;
			}
			const byte servoId = _servo.servoInfo[index].servoId;
			temperatures[index] = _motorTemperatures[index];
			positions[index] = sampleServo(servoId, temperatures[index]);
			if (!std::isfinite(positions[index]))
				for (unsigned retry = 0; retry < 5 && !std::isfinite(positions[index]); ++retry)
				{
					delayMicroseconds(50);
					positions[index] = sampleServo(servoId, temperatures[index]);
				}
			if (!std::isfinite(positions[index]))
				snprintf(errors[index], sizeof(errors[index]), "%s", _servo.servos.getLastError());
			if (std::isfinite(positions[index])) available |= 1 << (index);
		}
		cachePosition(positions, temperatures, available, errors);
	}

	void Luke::cachePosition(const float positions[6], const int temperatures[6], uint8_t available,
		const char errors[6][128])
	{
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		for (unsigned index = 0; index < 6; ++index) _motorTemperatures[index] = temperatures[index];
		memcpy(_motorErrors, errors, sizeof(_motorErrors));
		_availableMask.store(available);
		const float column =
			_dcMotor.pulsesPerMM > 0 ? float(_dcMotor.encoder.getCount()) / _dcMotor.pulsesPerMM : NAN;
		_dcMotor.leadScrewDisplacement = column;
		const float base =
			(_servo.servoInfo[0].centerPosition - positions[0]) / Constants::DEGREE_TO_STS_SCALE;
		const float arm =
			(_servo.servoInfo[1].centerPosition - positions[1]) / Constants::DEGREE_TO_STS_SCALE;
		xSemaphoreTake(_positionMutex, portMAX_DELAY);
		for (unsigned index = 0; index < 6; ++index)
		{
			_measured[index] = positions[index];
			if (std::isfinite(positions[index])) _lastMeasured[index] = positions[index];
		}
		_measuredColumn = column;
		_measuredCartesian = _kinematics.forwardKinematics(base, arm, column);
		xSemaphoreGive(_positionMutex);
		xSemaphoreGive(_motionMutex);
	}

	void Luke::stopMotion()
	{
		_dcMotor.targetPulses = _dcMotor.encoder.getCount();
		_dcMotor.setDirectPWM(0);
		_dcMotor.lockCurrentPosition();
		_haltMask |= _targetMask;
		_haltSent &= ~_targetMask;
		haltMotors();
		_activeId = 0;
		_targetMask = 0;
		_targetColumn = NAN;
	}

	// The bus driver reports only that a write was sent. So a motor is done when it is seen standing.
	void Luke::haltMotors()
	{
		for (unsigned index = 0; index < 6; ++index)
		{
			const uint8_t bit = 1 << index;
			if (!(_haltMask & bit)) continue;
			const bool readable = std::isfinite(_measured[index]);
			if (readable && (_haltSent & bit) && !(_motorMovingMask & bit) &&
				fabsf(_measured[index] - _haltTargets[index]) <= 20)
			{
				_haltMask &= ~bit;
				continue;
			}
			const float position = readable ? _measured[index] : _lastMeasured[index];
			if (!std::isfinite(position)) continue;
			_haltTargets[index] = lroundf(position);
			if (index == 0) _servo.rememberBaseTarget(_haltTargets[index]);
			_servo.servos.setTargetPosition(index + 1, _haltTargets[index], parameters.targetVelocitySteps);
			_haltSent |= bit;
		}
	}

	void Luke::setAngleTarget(unsigned index, float angle)
	{
		const float origin =
			index == 3 ? Constants::SERVO_4_HOME_POSITION : _servo.servoInfo[index].centerPosition;
		_targets[index] = lroundf(origin - angle * Constants::DEGREE_TO_STS_SCALE);
		_targetMask |= 1 << index;
	}

	bool Luke::prepareTargets(const Command &command, char *error, size_t size)
	{
		_targetMask = 0;
		_targetColumn = NAN;
		if (command.type == CommandType::Grip)
		{
			const auto &info = _servo.servoInfo[5];
			_targets[5] =
				lroundf(info.minPosition + command.percent * (info.maxPosition - info.minPosition) / 100);
			_targetMask = 32;
			_gripClosing = _targets[5] < _measured[5];
			_contactSince = 0;
			if (!_servo.servos.setTorqueLimit(6, servoTorque(command.torque)))
				return rejectCommand(error, size, _servo.servos.getLastError());
		}
		else if (command.type == CommandType::Joints)
		{
			for (unsigned index = 0; index < 5; ++index)
				if (command.jointMask & (1 << index))
				{
					setAngleTarget(index, command.angles[index]);
					if (index == 0) _commandedJoints.thetaOne = command.angles[0];
					if (index == 1)
					{
						_commandedJoints.thetaTwo = command.angles[1];
						_armPositive = command.angles[1] >= 0.f;
					}
				}
			_targetColumn = command.p;
			_commandedJoints.displacementZ = command.p;
		}

		else
			return prepareCartesianTargets(command, error, size);
		return true;
	}

	bool Luke::prepareCartesianTargets(const Command &command, char *error, size_t size)
	{
		float targetX = command.x, targetY = command.y, targetZ = command.z;
		auto joints = _kinematics.inverseKinematics(targetX, targetY, targetZ,
			_commandedJoints.thetaOne, _commandedJoints.thetaTwo, _commandedJoints.displacementZ,
			_dcMotor.leadScrewDisplacement, _armPositive);
		if (!joints.valid || !isJointAngleValid(1, joints.thetaOne) ||
			!isJointAngleValid(2, joints.thetaTwo))
			{
				joints = _kinematics.inverseKinematics(targetX, targetY, targetZ,
				_commandedJoints.thetaOne, _commandedJoints.thetaTwo, _commandedJoints.displacementZ,	_dcMotor.leadScrewDisplacement, !_armPositive);
				if (!joints.valid || !isJointAngleValid(1, joints.thetaOne) ||
					!isJointAngleValid(2, joints.thetaTwo))
					return rejectCommand(error, size, "Cartesian path exceeds workspace or joint limits");
				_armPositive = !_armPositive;
			}
			_commandedJoints.thetaOne = joints.thetaOne;
    	_commandedJoints.thetaTwo = joints.thetaTwo;
  		_commandedJoints.displacementZ = joints.displacementZ;
  		_commandedJoints.valid = true;
		setAngleTarget(0, joints.thetaOne);
		setAngleTarget(1, joints.thetaTwo);
		_targetColumn = joints.displacementZ;
		return true;
	}

	bool Luke::sendServoTargets(float percentage, float &expectedSeconds, char *error, size_t size)
	{
		for (byte id = 1; id <= 6; ++id)
		{
			if (!(_targetMask & (1 << (id - 1)))) continue;
			if (!std::isfinite(_measured[id - 1]))
			{
				snprintf(error, size, "%s motor did not respond", motorName(id));
				return false;
			}
			int speed = std::max(1,
				int((id == 1 ? parameters.servoOneVelocity : parameters.targetVelocitySteps) * percentage /
					100));
			expectedSeconds =
				std::max(expectedSeconds, fabsf(_targets[id - 1] - _measured[id - 1]) / speed);
			if (id == 1) _servo.rememberBaseTarget(_targets[0]);
			if (!_servo.servos.setTargetPosition(id, _targets[id - 1], speed))
				return rejectCommand(error, size, _servo.servos.getLastError());
			_haltMask &= ~(1 << (id - 1));
		}
		return true;
	}

	bool Luke::issueCommand(const Command &command, char *error, size_t size)
	{
		float expectedSeconds = 0;
		if (!prepareTargets(command, error, size) ||
			!sendServoTargets(command.speed, expectedSeconds, error, size))
			return false;
		if (std::isfinite(_targetColumn))
		{
			if (!_dcMotor.pidEnable)
				return rejectCommand(
					error, size, "Column PID disabled: home or calibrate column before moving");
			expectedSeconds = std::max(expectedSeconds,
				fabsf(_targetColumn - _dcMotor.leadScrewDisplacement) /
					std::max(.1f, 144.9f * _dcMotor.dcSpeedFactor * command.speed / 100));
			_dcMotor.userSpeedFactor = command.speed / 100;
			_dcMotor.targetPulses = lroundf(_targetColumn * _dcMotor.pulsesPerMM);
		}
		_commandTimeoutMs = std::max<uint32_t>(5000, uint32_t(expectedSeconds * 3000 + 2000));
		return true;
	}

	void Luke::notifyMotionWaiter(MotionQueue::Item &item)
	{
		if (!item.waiter) return;
		auto *waiter = static_cast<Waiter *>(item.waiter);
		waiter->result = item.result;
		xSemaphoreGive(waiter->signal);
		item.waiter = nullptr;
	}

	void Luke::finishMotion(MotionState state, const char *error)
	{
		auto &item = _motions.items[0];
		item.result.state = state;
		item.result.code = state == MotionState::Succeeded ? 200 : 409;
		snprintf(item.result.error, sizeof(item.result.error), "%s", error);
		notifyMotionWaiter(item);
		_motions.pop();
		_activeId = 0;
		if (state == MotionState::Succeeded)
		{
			_targetMask = 0;
			_targetColumn = NAN;
		}
	}

	void Luke::applyReplacement()
	{
		if (!_replacePending) return;
		stopMotion();
		if (_dcMotor.faulted && digitalRead(Constants::Pins::MOTOR_FAULT) == HIGH)
		{
			_dcMotor.faulted = false;
			_dcMotor.pidEnable = true;
		}
		_replacePending = false;
	}

	void Luke::applyStop()
	{
		if (!_stopPending.exchange(false)) return;
		while (_motions.count) finishMotion(MotionState::Cancelled, "Stopped");
		_replacePending = false;
		stopMotion();
		ledStrip(255, 0, 0);
	}

	void Luke::applyCancel()
	{
		if (_cancelPending) stopMotion();
		_cancelPending = false;
	}

	void Luke::motionTick()
	{
		samplePosition();
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		if (_haltMask) haltMotors();
		applyStop();
		applyCancel();
		applyReplacement();
		char error[128] = {};
		for (unsigned index = 0; index < 6; ++index)
			if (_servo.detected[index] && !checkServo(index, true, error, sizeof(error))) break;
		if (_dcMotor.faulted) snprintf(error, sizeof(error), "Column motor stalled or driver faulted");
		if (!_motions.count)
		{
			if (error[0] && !lastError[0])
			{
				snprintf(lastError, sizeof(lastError), "%s", error);
				stopMotion();
				ledStrip(255, 0, 0, LEDMode::BLINK);
				DebugPrint("%s\n", lastError);
			}
		}
		else if (_motions.items[0].result.state != MotionState::Failed)
			processMotion(error, sizeof(error));
		xSemaphoreGive(_motionMutex);
	}

	void Luke::startMotionCommand(const Command &command, uint32_t now, char *error, size_t size)
	{
		auto &item = _motions.items[0];
		_activeId = item.result.id;
		_activeCommand = item.command_index;
		item.result.state = MotionState::Running;
		_commandStart = now;
		_settledSince = 0;
		_progressTime = now;
		_lastDistance = INFINITY;
		if (command.type != CommandType::Trajectory)
		{
			issueCommand(command, error, size);
			return;
		}
		_trajectoryStart = _measuredCartesian;
		if (std::isfinite(_trajectoryStart.z)) _trajectoryStart.z = reachableHeight(_trajectoryStart.z);
		if (!std::isfinite(_trajectoryStart.x) || !std::isfinite(_trajectoryStart.y) ||
			!std::isfinite(_trajectoryStart.z))
		{
			snprintf(error, size, "Trajectory start unknown: the position of the arm is not measured");
			return;
		}
		const float height = travelHeight(command, _trajectoryStart.z);
		float distance = hypotf(command.x - _trajectoryStart.x, command.y - _trajectoryStart.y) +
			fabsf(height - _trajectoryStart.z) + fabsf(height - command.z);
		_trajectoryDuration = std::max<uint32_t>(1000, uint32_t(distance / command.speed * 1000));
	}

	bool Luke::advanceTrajectory(const Command &command, uint32_t now, char *error, size_t size)
	{
		if (command.type != CommandType::Trajectory || error[0]) return true;
		float progress = std::min(1.f, float(now - _commandStart) / _trajectoryDuration);
		auto target = pathPoint(command, _trajectoryStart, progress);
		issueCommand(target, error, size);
		return progress >= 1;
	}

	float Luke::targetDistance(bool &reached, char *error, size_t size)
	{
		float distance = 0;
		reached = true;
		for (unsigned index = 0; index < 6; ++index)
			if (_targetMask & (1 << index))
			{
				if (!checkServo(index, true, error, size)) break;
				const float delta = fabsf(_targets[index] - _measured[index]);
				distance += delta;
				if (delta > 20 || (_motorMovingMask & (1 << index))) reached = false;
			}
		if (std::isfinite(_targetColumn))
		{
			float delta = fabsf(_targetColumn - _dcMotor.leadScrewDisplacement);
			distance += delta * Constants::DEGREE_TO_STS_SCALE;
			if (delta > 1) reached = false;
			if (!_dcMotor.pidEnable)
				snprintf(error, size, "%s", _dcMotor.stalled ? columnError() : "Column motor stalled or PID disabled before reaching target");
		}
		return distance;
	}

	void Luke::updateGripContact(const Command &command, uint32_t now, char *error, size_t size)
	{
		int load = std::isfinite(_measured[5]) ? _gripLoad : -1;
		if (load < 0)
			snprintf(error, size, "Gripper motor load feedback unavailable");
		else if (load >= servoTorque(command.torque) * 0.9f && !(_motorMovingMask & 32))
		{
			if (!_contactSince) _contactSince = now;
			if (now - _contactSince >= 250) _settledSince = now - 150;
		}
		else
			_contactSince = 0;
	}

	void Luke::checkMotionProgress(const Command &command, uint32_t now, bool pathDone,
		bool reached, float distance, char *error, size_t size)
	{
		if (distance + 3 < _lastDistance || !pathDone)
		{
			_lastDistance = distance;
			_progressTime = now;
		}
		if (pathDone && reached)
		{
			if (!_settledSince) _settledSince = now;
		}
		else
			_settledSince = 0;
		if (command.type == CommandType::Grip && _gripClosing && !reached && !error[0])
			updateGripContact(command, now, error, size);
		const uint32_t timeout =
			command.type == CommandType::Trajectory ? _trajectoryDuration * 3 + 5000 : _commandTimeoutMs;
		if (!error[0] && now - _commandStart > timeout)
			snprintf(error, size, "%s command did not reach its target within expected movement time",
				commandTypeName(command.type));
		else if (!error[0] && pathDone && !reached && now - _progressTime > 2500)
			{
				snprintf(
				error, size, "%s command stalled before reaching target", commandTypeName(command.type));
			}
	}

	void Luke::failMotion(const Command &command, const char *error)
	{
		auto &item = _motions.items[0];
		snprintf(lastError, sizeof(lastError), "%s failed: %s",
			item.motion.description[0] ? item.motion.description : commandTypeName(command.type), error);
		DebugPrint("%s\n", lastError);
		stopMotion();
		item.result.state = MotionState::Failed;
		item.result.code = 409;
		snprintf(item.result.error, sizeof(item.result.error), "%s", error);
		notifyMotionWaiter(item);
		ledStrip(255, 0, 0, LEDMode::BLINK);
	}

	static float finiteOrZero(float value) { return std::isfinite(value) ? value : 0.f; }

	void Luke::processMotion(char *error, size_t size)
	{
		auto &item = _motions.items[0];
		auto &command = item.motion.commands[item.command_index];
		const uint32_t now = millis();
		bool starting = _activeId != item.result.id || _activeCommand != item.command_index;
		if (command.type == CommandType::Gamepad)
		{
			if (starting)
			{
				_activeId = item.result.id;
				_activeCommand = item.command_index;
				item.result.state = MotionState::Running;
				_lastJogMs = now;
				command.x = finiteOrZero(_measuredCartesian.x);
				command.y = finiteOrZero(_measuredCartesian.y);
				command.z = finiteOrZero(_measuredColumn);
				if (std::isfinite(_measured[0]))
					_commandedJoints.thetaOne =
						(_servo.servoInfo[0].centerPosition - _measured[0]) / Constants::DEGREE_TO_STS_SCALE;
				if (std::isfinite(_measured[1]))
					_commandedJoints.thetaTwo =
						(_servo.servoInfo[1].centerPosition - _measured[1]) / Constants::DEGREE_TO_STS_SCALE;
				for (unsigned idx = 0; idx < 5; ++idx)
				{
					const float origin = idx == 3 ? Constants::SERVO_4_HOME_POSITION : _servo.servoInfo[idx].centerPosition;
					command.angles[idx] = isMotorDetected(idx + 1) ? finiteOrZero((origin - _measured[idx]) / Constants::DEGREE_TO_STS_SCALE) : 0.0f;
				}
				const float span = _servo.servoInfo[5].maxPosition - _servo.servoInfo[5].minPosition;
				command.percent = (isMotorDetected(6) && span > 0) ? constrain(finiteOrZero(100.0f * (_measured[5] - _servo.servoInfo[5].minPosition) / span), 0.0f, 100.0f) : 0.0f;
				if (isMotorDetected(6)) _servo.servos.setTorqueLimit(6, servoTorque(command.torque));
			}
			if (!error[0]) stepGamepad(command, now, error, size);
			if (error[0]) failMotion(command, error);
			return;
		}
		if (starting && !error[0]) startMotionCommand(command, now, error, size);
		bool pathDone = advanceTrajectory(command, now, error, size);
		bool reached;
		float distance = targetDistance(reached, error, size);
		checkMotionProgress(command, now, pathDone, reached, distance, error, size);
		if (error[0])
			failMotion(command, error);
		else if (_settledSince && now - _settledSince >= 150)
			if (++item.command_index == item.motion.count) finishMotion(MotionState::Succeeded);
	}

	static void writeCommand(JsonObject object, const Command &command)
	{
		object["type"] = commandTypeName(command.type);
		object["speedPercentage"] = command.speed;
		if (command.type == CommandType::Grip)
		{
			object["percent"] = command.percent;
			object["torque"] = command.torque;
		}
		else if (command.type == CommandType::Joints)
		{
			for (unsigned joint = 0; joint < 5; ++joint)
				if (command.jointMask & (1 << joint))
					object[String("j") + String(joint + 1)] = command.angles[joint];
			if (std::isfinite(command.p)) object["p"] = command.p;
		}
		else if (command.type == CommandType::Gamepad)
		{
			object["x"] = command.x;
			object["y"] = command.y;
			object["z"] = command.z;
			object["j3"] = command.angles[2];
			object["j4"] = command.angles[3];
			object["j5"] = command.angles[4];
			object["percent"] = command.percent;
		}
		else
		{
			object["x"] = command.x;
			object["y"] = command.y;
			object["z"] = command.z;
			if (command.type == CommandType::Trajectory) object["clearance_z"] = command.clearance_z;
		}
	}

	void Luke::writeMotorPositions(JsonArray motors)
	{
		for (byte id = 1; id <= 6; ++id)
			if (isMotorDetected(id))
			{
				auto motor = motors.add<JsonObject>();
				motor["name"] = motorName(id);
				const float origin =
					id == 4 ? Constants::SERVO_4_HOME_POSITION : _servo.servoInfo[id - 1].centerPosition;
				if (id != 6)
					motor["angle"] =
						finiteOrZero((origin - _measured[id - 1]) / Constants::DEGREE_TO_STS_SCALE);
				else
				{
					const float span = _servo.servoInfo[5].maxPosition - _servo.servoInfo[5].minPosition;
					motor["percent"] = span
						? constrain(
								finiteOrZero(100 * (_measured[5] - _servo.servoInfo[5].minPosition) / span), 0.f,
								100.f)
						: 0.f;
				}
			}
	}

	void Luke::writePosition(JsonDocument &doc)
	{
		writeMotorPositions(doc["motors"].to<JsonArray>());
		auto cart = doc["cartesian_mm"].to<JsonObject>();
		doc["column_height_mm"] = finiteOrZero(_measuredColumn);
		const bool poseKnown = std::isfinite(_measuredCartesian.x) &&
			std::isfinite(_measuredCartesian.y) && std::isfinite(_measuredCartesian.z);
		cart["x"] = poseKnown ? _measuredCartesian.x : 0;
		cart["y"] = poseKnown ? _measuredCartesian.y : 0;
		cart["z"] = poseKnown ? _measuredCartesian.z : 0;
	}

	static void writeMotionSummary(JsonObject summary, const MotionQueue::Item &item, bool current)
	{
		summary["description"] = item.motion.description;
		if (current)
		{
			if (item.result.state == MotionState::Failed) summary["state"] = "Failed";
			writeCommand(summary["command"].to<JsonObject>(), item.motion.commands[item.command_index]);
		}
		else
			summary["last_motion_ms"] = item.issued_at_ms;
		auto commands = summary[current ? "remaining_commands" : "commands"].to<JsonArray>();
		for (unsigned index = item.command_index + (current ? 1 : 0); index < item.motion.count;
			++index)
			writeCommand(commands.add<JsonObject>(), item.motion.commands[index]);
	}

	void Luke::motionSnapshot(JsonDocument &doc)
	{
		xSemaphoreTake(_positionMutex, portMAX_DELAY);
		writePosition(doc);
		xSemaphoreGive(_positionMutex);
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		doc["last_motion_ms"] = _hasMotion ? _lastMotionIssuedAt : 0;
		doc["current_motion"] = nullptr;
		auto pending = doc["pending_motions"].to<JsonArray>();
		for (unsigned index = 0; index < _motions.count; ++index)
		{
			const bool current = index == 0;
			auto summary = current ? doc["current_motion"].to<JsonObject>() : pending.add<JsonObject>();
			writeMotionSummary(summary, _motions.items[index], current);
		}
		xSemaphoreGive(_motionMutex);
	}

	void Luke::acceptedMotion(JsonObject object, bool resumed)
	{
		object["motions"] = 0;
		object["description"] = "";
		if (!_motionMutex) return;
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		object["motions"] = _motions.count;
		if (_motions.count)
			object["description"] =
				(resumed ? _motions.items[0] : _motions.items[_motions.count - 1]).motion.description;
		xSemaphoreGive(_motionMutex);
	}

	void Luke::appendErrors(JsonArray errors)
	{
		if (!initialized())
		{
			if (lastError[0]) errors.add(lastError);
			return;
		}
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		if (lastError[0]) errors.add(lastError);
		uint8_t available = _availableMask.load();
		for (unsigned index = 0; index < 6; ++index)
			if (_servo.detected[index])
			{
				if (_motorErrors[index][0])
					errors.add(_motorErrors[index]);
				else if (!(available & (1 << index)))
					errors.add(String(motorName(index + 1)) + " motor is not responding");
				else if (_motorTemperatures[index] >= Constants::MAX_SERVO_TEMP_CELSIUS)
					errors.add(String(motorName(index + 1)) + " motor temperature is " +
						_motorTemperatures[index] + " C");
			}
		if (!_servo.calibServos) errors.add("Servo motors are not calibrated");
		if (_dcMotor.stalled)
			errors.add(columnError());
		else if (!_dcMotor.pidEnable)
			errors.add(_dcMotor.faulted ? "Column motor stalled or driver faulted"
																	: "Column is not homed or calibrated");
		xSemaphoreGive(_motionMutex);
	}

	void Luke::recordTaughtPoint()
	{
		xSemaphoreTake(_positionMutex, portMAX_DELAY);
		float measuredServos[6];
		for (int i = 0; i < 6; ++i) measuredServos[i] = _measured[i];
		const float columnHeight = _measuredColumn;
		xSemaphoreGive(_positionMutex);
		Command jointCommand = Command::joints({}, 65);
		jointCommand.jointMask = 0;
		for (unsigned index = 0; index < 5; ++index)
		{
			if (!isMotorDetected(index + 1) || !std::isfinite(measuredServos[index])) continue;
			const float origin =
				index == 3 ? Constants::SERVO_4_HOME_POSITION : _servo.servoInfo[index].centerPosition;
			jointCommand.angles[index] =(origin - measuredServos[index]) / DEGREE_TO_STS_SCALE;
			jointCommand.jointMask |= (1 << index);
		}
		if (std::isfinite(columnHeight))
			jointCommand.p = constrain(columnHeight, 0.0f, parameters.movableZDistance);
		if (!jointCommand.jointMask && std::isnan(jointCommand.p))
		{
			ledStrip(255, 0, 0);
			delay(80);
			ledStrip(0, 0, 255);
			return;
		}
		_taughtCommands.push_back(jointCommand);
		uint8_t stepCount = 1;
		if (isMotorDetected(6) && std::isfinite(measuredServos[5]))
		{
			const auto &info = _servo.servoInfo[5];
			const float span = info.maxPosition - info.minPosition;
			if (span > 0)
			{
				const float gripPercent = 100.0f * (measuredServos[5] - info.minPosition) / span;
				if (std::isnan(_lastTaughtGrip) || fabsf(gripPercent - _lastTaughtGrip) > 3.0f)
				{
					_taughtCommands.push_back(Command::grip(gripPercent));
					_lastTaughtGrip = gripPercent;
					stepCount = 2;
				}
			}
		}
		_taughtStepSizes.push_back(stepCount);
		DebugPrint("Teach: saved point %u (%u total commands)\n",
			unsigned(_taughtStepSizes.size()), unsigned(_taughtCommands.size()));
		ledStrip(0, 255, 0);
		delay(80);
		ledStrip(0, 0, 255);
	}

	void Luke::deleteLastTaughtPoint()
	{
		if (_taughtStepSizes.empty())
		{
			ledStrip(255, 0, 0);
			delay(80);
			ledStrip(0, 0, 255);
			return;
		}
		const uint8_t countToRemove = _taughtStepSizes.back();
		_taughtStepSizes.pop_back();
		for (uint8_t i = 0; i < countToRemove && !_taughtCommands.empty(); ++i)
			_taughtCommands.pop_back();
		_lastTaughtGrip = NAN;
		for (auto command = _taughtCommands.rbegin(); command != _taughtCommands.rend(); ++command)
		{
			if (command->type == CommandType::Grip)
			{
				_lastTaughtGrip = command->percent;
				break;
			}
		}
		DebugPrint("Teach: deleted point (%u points remaining)\n", unsigned(_taughtStepSizes.size()));
		ledStrip(255, 128, 0);
		delay(80);
		ledStrip(0, 0, 255);
	}

	void Luke::playTaughtProgram()
	{
		if (_taughtCommands.empty())
		{
			DebugPrint("Teach: no points recorded to play\n");
			ledStrip(255, 0, 0);
			delay(100);
			ledStrip(_teachMode ? 0 : 255, _teachMode ? 0 : 255, 255);
			return;
		}
		DebugPrint("Teach: playing %u points (%u commands)\n",
			unsigned(_taughtStepSizes.size()), unsigned(_taughtCommands.size()));
		ledStrip(0, 255, 128);
		size_t idx = 0;
		unsigned batchNum = 0;
		while (idx < _taughtCommands.size())
		{
			Motion batch("Teach Replay", {});
			batch.count = 0;
			while (idx < _taughtCommands.size() && batch.count < Motion::MaxCommands)
				batch.commands[batch.count++] = _taughtCommands[idx++];
			const MotionResult res = (batchNum == 0)
				? execute(batch, MotionMode::Replace) : execute(batch, MotionMode::Queue);
			if (res.code != 200)
			{
				DebugPrint("Teach replay rejected at batch %u: %s\n", batchNum, res.error);
				ledStrip(255, 0, 0);
				return;
			}
			++batchNum;
		}
	}

	void Luke::handleTeachButtons(const Gamepad::GamepadState &state)
	{
		static bool prevNorth = false, prevSouth = false, prevEast = false, prevWest = false;
		if (state.buttonNorth && !prevNorth)
		{
			_teachMode = !_teachMode;
			if (_teachMode)
			{
				_lastTaughtGrip = NAN;
				ledStrip(0, 0, 255);
				DebugPrint("Teach mode STARTED (%u existing points)\n", unsigned(_taughtStepSizes.size()));
			}
			else
			{
				ledStrip(255, 255, 255);
				DebugPrint("Teach mode FINISHED (%u points saved)\n", unsigned(_taughtStepSizes.size()));
			}
		}
		if (_teachMode && state.buttonSouth && !prevSouth)
			recordTaughtPoint();
		if (_teachMode && state.buttonEast && !prevEast)
			deleteLastTaughtPoint();
		if (state.buttonWest && !prevWest)
			playTaughtProgram();
		prevNorth = state.buttonNorth;
		prevSouth = state.buttonSouth;
		prevEast = state.buttonEast;
		prevWest = state.buttonWest;
	}

	void Luke::flipArmElbow()
	{
		xSemaphoreTake(_positionMutex, portMAX_DELAY);
		Coordinates cart = _measuredCartesian;
		float colZ = _measuredColumn;
		xSemaphoreGive(_positionMutex);
		if (!std::isfinite(cart.x) || !std::isfinite(cart.y) || !std::isfinite(cart.z) || !std::isfinite(colZ))
			return;
		const bool flippedSide = !_armPositive;
		auto joints = _kinematics.inverseKinematics(cart.x, cart.y, cart.z,
			_commandedJoints.thetaOne, _commandedJoints.thetaTwo, colZ, colZ, flippedSide);
		if (joints.valid && isJointAngleValid(1, joints.thetaOne) && isJointAngleValid(2, joints.thetaTwo))
		{
			_armPositive = flippedSide;
			execute(Motion("Flip elbow", {Command::joints({joints.thetaOne, joints.thetaTwo}, NAN, 65.0f)}),
				MotionMode::Replace);
		}
		else
		{
			ledStrip(255, 0, 0);
			delay(80);
			ledStrip(_teachMode ? 0 : 255, _teachMode ? 0 : 255, 255);
		}
	}

	void Luke::stepGamepad(Command &command, uint32_t now, char *error, size_t size)
	{
		static bool zActive = false;
		static uint32_t zStartMs = 0;
		static float zStartPos = 0.0f, zLastDir = 0.0f;
		auto finishZ = [&]()
		{
			if (!zActive || !_dcMotorInitialized || !_dcMotor.pidEnable) return;
			const float curZ = std::isfinite(_measuredColumn) ? _measuredColumn : zStartPos;
			if (now - zStartMs < 130 && zLastDir != 0.0f)
			{
				const float nudgeZ = constrain(zStartPos + zLastDir * 0.5f, 0.0f, parameters.movableZDistance);
				_dcMotor.userSpeedFactor = 0.25f;
				_dcMotor.targetPulses = lroundf(nudgeZ * _dcMotor.pulsesPerMM);
				command.z = nudgeZ;
			}
			else
			{
				_dcMotor.targetPulses = _dcMotor.encoder.getCount();
				command.z = curZ;
			}
			zActive = false;
			zLastDir = 0.0f;
		};
		if (!hasJogRate(_jogRate) || now - _lastJogMs > 250)
		{
			finishZ();
			_jogRate = {};
			finishMotion(MotionState::Succeeded);
			return;
		}
		const float scale = command.speed / 100.0f;
		const bool cartesianMode = _jogRate.jointMask != 0;
		_targetMask = 0;
		if (_jogRate.z != 0.0f)
		{
			if (!_dcMotor.pidEnable)
			{
				snprintf(error, size, "Column PID disabled: home or calibrate column first");
				return;
			}
			const float dir = _jogRate.z > 0.0f ? 1.0f : -1.0f;
			if (!zActive || dir != zLastDir)
			{
				zActive = true;
				zStartMs = now;
				zStartPos = std::isfinite(_measuredColumn) ? _measuredColumn : command.z;
				zLastDir = dir;
			}
			const float stickMag = fabsf(_jogRate.z);
			_dcMotor.userSpeedFactor = constrain(0.08f + 0.92f * stickMag * stickMag * scale, 0.08f, 1.0f);
			const float goalZ = dir > 0.0f ? parameters.movableZDistance : 0.0f;
			_dcMotor.targetPulses = lroundf(goalZ * _dcMotor.pulsesPerMM);
			command.z = finiteOrZero(_measuredColumn);
		}
		else
		{
			finishZ();
		}
		if (cartesianMode && (_jogRate.x != 0.0f || _jogRate.y != 0.0f || _jogRate.z != 0.0f))
		{
			if (!std::isfinite(_measuredCartesian.x) || !std::isfinite(_measuredCartesian.y) ||
				!std::isfinite(_measuredCartesian.z))
			{
				snprintf(error, size, "Current Cartesian position unknown");
				return;
			}
			float cartZ = _measuredCartesian.z;
			float colZ = std::isfinite(_measuredColumn) ? _measuredColumn : 0.0f;
			Coordinates next{command.x, command.y, cartZ};
			if (_jogRate.x != 0.0f || _jogRate.y != 0.0f)
			{
				next = _kinematics.validateCartesian(
					{command.x + _jogRate.x * 6.0f * scale, command.y + _jogRate.y * 6.0f * scale, cartZ});
				if (fabsf(next.x - _measuredCartesian.x) > 25.0f) next.x = command.x;
				if (fabsf(next.y - _measuredCartesian.y) > 25.0f) next.y = command.y;
			}
			auto joints = _kinematics.inverseKinematics(next.x, next.y, cartZ,
				_commandedJoints.thetaOne, _commandedJoints.thetaTwo, colZ, colZ, _armPositive);
			if (joints.valid && isJointAngleValid(1, joints.thetaOne) && isJointAngleValid(2, joints.thetaTwo))
			{
				command.x = next.x;
				command.y = next.y;
				_commandedJoints.thetaOne = joints.thetaOne;
				_commandedJoints.thetaTwo = joints.thetaTwo;
				command.angles[0] = joints.thetaOne;
				command.angles[1] = joints.thetaTwo;
				setAngleTarget(0, joints.thetaOne);
				setAngleTarget(1, joints.thetaTwo);
			}
			else if (_jogRate.x == 0.0f && _jogRate.y == 0.0f)
			{
				command.x = _measuredCartesian.x;
				command.y = _measuredCartesian.y;
			}
		}
		for (unsigned idx = 0; idx < 5; ++idx)
		{
			if (_jogRate.angles[idx] == 0.0f || !isMotorDetected(idx + 1)) continue;
			const float next = command.angles[idx] + _jogRate.angles[idx] * 3.5f * scale;
			if (isJointAngleValid(idx + 1, next))
			{
				command.angles[idx] = next;
				setAngleTarget(idx, next);
				if (idx == 0) _commandedJoints.thetaOne = next;
				if (idx == 1)
				{
					_commandedJoints.thetaTwo = next;
					_armPositive = next >= 0.0f;
				}
				if (idx <= 1 && std::isfinite(_measuredCartesian.x) && std::isfinite(_measuredCartesian.y))
				{
					command.x = _measuredCartesian.x;
					command.y = _measuredCartesian.y;
				}
			}
		}
		if (_jogRate.percent != 0.0f && isMotorDetected(6) && _servo.calibServos)
		{
			const auto &info = _servo.servoInfo[5];
			if (info.minPosition < info.maxPosition)
			{
				command.percent = constrain(command.percent + _jogRate.percent * 5.0f * scale, 0.0f, 100.0f);
				_targets[5] = lroundf(info.minPosition + command.percent * (info.maxPosition - info.minPosition) / 100.0f);
				_targetMask |= 32;
			}
		}
		float dummy = 0.0f;
		sendServoTargets(command.speed, dummy, error, size);
	}
}
