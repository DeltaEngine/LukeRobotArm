#include "debug.h"
#include "Luke.h"
#include <Preferences.h>
#include <esp_task_wdt.h>
namespace lukeRobot
{
	using namespace Constants;
	Luke::Luke()
			: strip(LED_COUNT, Pins::LED_STRIP, NEO_GRB + NEO_KHZ800), _dcMotor(&parameters),
				_servo(&parameters), _kinematics(&parameters)
	{
	}

	bool Luke::failInitialization(const char *error)
	{
		if (error != lastError) snprintf(lastError, sizeof(lastError), "%s", error);
		DebugPrint("Luke::begin failed: %s\n", lastError);
		ledStrip(255, 0, 0, LEDMode::BLINK);
		return false;
	}

	void Luke::loadCalibration()
	{
		Preferences preferences;
		preferences.begin("lukeStorage", true);
		_servo.calibServos = preferences.getBool("calibServos", false);
		_calibDC = preferences.getBool("calibDC", false);
		_dcMotor.pulsesPerMM =
			preferences.isKey("pulsesPerMM") ? preferences.getFloat("pulsesPerMM", 67.5f) : 67.5f;
		preferences.end();
		DebugPrint("Luke::begin storage calibServos=%d calibDC=%d pulsesPerMM=%.2f\n",
			_servo.calibServos, _calibDC, _dcMotor.pulsesPerMM);
	}

	bool Luke::initializeMotors()
	{
		if (!_servo.begin())	return failInitialization(_servo.getLastError());
		gripperType = _servo.identifyGripper();
		parameters.begin(gripperType);
		DebugPrint("Luke::begin servos %u gripper %u ids", unsigned(_servo.numberOfServos),
			unsigned(gripperType));
		for (byte index = 0; index < MAX_NUMBER_OF_SERVOS; ++index)
			if (_servo.detected[index]) DebugPrint(" %u", _servo.servoInfo[index].servoId);
		DebugPrint("%s\n", _servo.numberOfServos ? "" : " none");
		if (!_servo.detected[BASE_SERVO_INDEX] || !_servo.detected[ARM_SERVO_INDEX])
		{
			snprintf(lastError, sizeof(lastError),
				"Base and Arm servo motors not found, unable to move the robot arm. Found servos: %u",
				unsigned(_servo.numberOfServos));
			return failInitialization(lastError);
		}
		_dcMotor.begin();
		_dcMotorInitialized = _dcMotor.PIDTask != nullptr;
		if (!_dcMotorInitialized) return failInitialization("Failed to initialize column PID task");
		pinMode(Pins::PCB_POWER_LED, OUTPUT);
		digitalWrite(Pins::PCB_POWER_LED, LOW);
		pinMode(Pins::FAN_CONTROL, OUTPUT);
		return true;
	}

	bool Luke::homingStopped()
	{
		if (!stopped()) return false;
		stopColumnHoming();
		_servo.haltAll(!_rehoming);
		strcpy(lastError, _rehoming ? "Stopped while the column was homed; /release tries again"
																: "Stopped while homing; switch the robot off and on again");
		return true;
	}

	static bool restartedByFault()
	{
		const auto reason = esp_reset_reason();
		return reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT ||
			reason == ESP_RST_WDT;
	}

	const char *Luke::reasonToWait()
	{
		if (_servo.calibServos && !_servo.baseKnown && esp_reset_reason() != ESP_RST_POWERON)
			return "Base angle unknown after a restart. Clear the area, then /release: the base turns slowly to its end stop";
		if (restartedByFault())
			return "Restarted after a fault. Clear the area, then /release: the arm moves to its start position";
		return stopped() ? "Stopped before homing. Clear the area, then /release: the arm moves to its start position" : nullptr;
	}

	// Only motors were found so far, nothing has moved yet.
	void Luke::waitForRelease()
	{
		_servo.recoverBase();
		const char *reason = reasonToWait();
		if (!reason) return;
		stop();
		_busy.store(false);
		strcpy(lastError, reason);
		ledStrip(255, 0, 0);
		_gamepadStarted = _gamepad.begin();
		while (stopped())
		{
			_gamepad.update();
			releaseByGamepad(_gamepad.isConnected() && _gamepad.getState().startButton);
			delay(25);
		}
		_busy.store(true);
		_stopPending.store(false);
		lastError[0] = 0;
	}

	// Called while the arm stands. The new firmware needs the angle, or the base must be near the middle.
	bool Luke::prepareRestart()
	{
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		const bool ready = _servo.storeBase() || !_servo.baseKnown ||
			fabsf(_servo.baseNow - _servo.servoInfo[BASE_SERVO_INDEX].centerPosition) <= 1000;
		if (ready)
		{
			stop();
			_updating.store(true);
		}
		xSemaphoreGive(_motionMutex);
		return ready;
	}

	// Without a new firmware. The arm stays stopped until somebody calls /release.
	void Luke::updateEnded()
	{
		_updating.store(false);
	}

	bool Luke::begin()
	{
		const esp_task_wdt_config_t watchdog = {2000, 1 << 0, true};
		if (esp_task_wdt_reconfigure(&watchdog) != ESP_OK) esp_task_wdt_init(&watchdog);
		_busy.store(true);
		const bool ready = home();
		if (!ready && homingStopped()) failInitialization(lastError);
		_busy.store(false);
		return ready;
	}

	bool Luke::home()
	{
		_initialized.store(false);
		lastError[0] = 0;
		ledStrip(255, 255, 0, LEDMode::BLINK);
		DebugPrint("Luke::begin\n");
		if (!_motionMutex || !_positionMutex)
			return failInitialization("Failed to allocate motion synchronization");
		loadCalibration();
		if (!initializeMotors()) return false;
		waitForRelease();
		ledStrip(255, 128, 0, LEDMode::BLINK);
		DebugPrint("Luke::begin %s Feetech motors\n", _servo.calibServos ? "homing" : "calibrating");
		if (!(_servo.calibServos ? _servo.homeBaseServo() : _servo.calibrateServos()))
			return failInitialization(_servo.getLastError());
		DebugPrint("Luke::begin column %s\n", _calibDC ? "homing" : "calibration");
		if (!homeColumn(!_calibDC) || !parkHomedPose()) return failInitialization(lastError);
		_servo.slow = false;
		if (!_gamepadStarted) _gamepad.begin();
		if (xTaskCreatePinnedToCore(
					lukeTaskWrapper, "motionExecutor", 8192, this, 1, &_lukeTaskHandle, 1) != pdPASS)
			return failInitialization("Failed to start motion executor");
		_initialized.store(true);
		ledStrip(255, 255, 255);
		DebugPrint("Luke::begin ready\n");
		return true;
	}

	bool Luke::queueHomedPose()
	{
		samplePosition();
		Motion homePose("Homing", {Command::joints({}, parameters.movableZDistance / 2)});
		if (_servo.detected[3])
		{
			auto wrist = Command::joints({});
			wrist.jointMask = 1 << 3;
			wrist.angles[3] = 0;
			homePose.commands[homePose.count++] = wrist;
		}
		if (_servo.detected[5]) homePose.commands[homePose.count++] = Command::grip(10);
		xSemaphoreTake(_motionMutex, portMAX_DELAY);
		bool accepted = validateMotion(homePose, lastError, sizeof(lastError), false) &&
			_motions.push(homePose, nullptr, millis());
		if (accepted)
		{
			_hasMotion = true;
			_lastMotionIssuedAt = _motions.items[_motions.count - 1].issued_at_ms;
		}
		xSemaphoreGive(_motionMutex);
		if (!accepted && !lastError[0]) strcpy(lastError, "Homing motion was rejected");
		return accepted;
	}

	bool Luke::parkHomedPose()
	{
		if (!queueHomedPose()) return false;
		DebugPrint("Luke::begin Homing motion queued\n");
		for (;;)
		{
			motionTick();
			if (homingStopped()) return false;
			xSemaphoreTake(_motionMutex, portMAX_DELAY);
			bool done = _motions.count == 0;
			bool stopped = !done && _motions.items[0].result.state == MotionState::Failed;
			xSemaphoreGive(_motionMutex);
			if (stopped) return false;
			if (done)
			{
				_armPositive = (_servo.servoInfo[1].centerPosition - _measured[1]) >= 0.0f;
				return true;
			}
			delay(20);
		}
	}

	bool Luke::handColumnClearance()
	{
		for (byte index : {ARM_SERVO_INDEX, WRIST_ROLL_INDEX, WRIST_PITCH_INDEX, WRIST_YAW_INDEX})
			if (_servo.detected[index])
			{
				if (homingStopped()) return false;
				const float angle = (index == WRIST_PITCH_INDEX) ? -90 : 0;
				const float origin =
					index == WRIST_PITCH_INDEX ? Constants::SERVO_4_HOME_POSITION : _servo.servoInfo[index].centerPosition;
				int target = lroundf(origin - angle * DEGREE_TO_STS_SCALE);
				const bool outsideRange = target < _servo.servoInfo[index].minPosition ||
					target > _servo.servoInfo[index].maxPosition;
				if (outsideRange ||
					!_servo.servos.setTargetPosition(_servo.servoInfo[index].servoId, target, parameters.targetVelocitySteps))
				{
					snprintf(lastError, sizeof(lastError), "%s",
						outsideRange ? "Column clearance pose exceeds calibrated wrist range"
												 : _servo.servos.getLastError());
					DebugPrint("Luke::begin clearance servo %u failed: %s\n", _servo.servoInfo[index].servoId, lastError);
					return false;
				}
				if (!waitForClearance(_servo.servoInfo[index].servoId, target))
				{
					DebugPrint("Luke::begin clearance servo %u failed: %s\n", _servo.servoInfo[index].servoId, lastError);
					return false;
				}
			}
		return true;
	}

	bool Luke::waitForClearance(byte id, int target)
	{
		uint32_t started = millis();
		unsigned misses = 0;
		while (millis() - started < 30000)
		{
			if (homingStopped()) return false;
			float position = _servo.readPosition(id);
			if (!std::isfinite(position))
			{
				if (++misses >= 5) break;
				delay(20);
				continue;
			}
			misses = 0;
			if (fabsf(position - float(target)) <= 20) return true;
			delay(20);
		}
		snprintf(lastError, sizeof(lastError), "%s",
			misses >= 5 ? _servo.servos.getLastError()
									: "Column clearance pose failed: wrist or arm did not reach target");
		_servo.servos.setTargetVelocity(id, 0);
		return false;
	}

	void Luke::stopColumnHoming()
	{
		analogWrite(Pins::MOTOR_PWM, 0);
		digitalWrite(Pins::MOTOR_SLEEP, LOW);
		_dcMotor.pidEnable = false;
		_dcMotor.targetPulses = _dcMotor.encoder.getCount();
	}

	void Luke::startColumnHoming(bool up)
	{
		_dcMotor.setDirectPWM(0);
		digitalWrite(Pins::MOTOR_SLEEP, LOW);
		delay(5);
		digitalWrite(Pins::MOTOR_SLEEP, HIGH);
		digitalWrite(Pins::MOTOR_DIRECTION, up ? HIGH : LOW);
		analogWrite(Pins::MOTOR_PWM, 200);
	}

	bool Luke::columnHomingFault(bool up, uint32_t started, uint32_t &faultSince)
	{
		const uint32_t now = millis();
		const uint32_t elapsed = now - started;
		const bool faultPin = digitalRead(Pins::MOTOR_FAULT) == LOW;
		if (elapsed < 100 || !faultPin)
			faultSince = 0;
		else if (!faultSince)
			faultSince = now;
		const bool fault = faultSince && now - faultSince >= 40;
		if (!fault && elapsed < 30000) return false;
		stopColumnHoming();
		strcpy(lastError,
			fault ? "Column driver fault during homing"
						: "Column homing timed out: no end stop detected");
		DebugPrint("Column %s failed after %lu ms: %s (fault pin %s for %lu ms, %.2f A)\n",
			up ? "up" : "down", elapsed, lastError, faultPin ? "low" : "high",
			faultSince ? now - faultSince : 0, _dcMotor.currentValueFast());
		return true;
	}

	bool Luke::seekColumnEnd(bool up)
	{
		if (homingStopped()) return false;
		startColumnHoming(up);
		const long startCount = _dcMotor.encoder.getCount();
		long anchor = startCount;
		const uint32_t started = millis();
		uint32_t stillSince = started;
		uint32_t faultSince = 0;
		for (;;)
		{
			const uint32_t now = millis();
			if (homingStopped() || columnHomingFault(up, started, faultSince)) return false;
			const long count = _dcMotor.encoder.getCount();
			if (abs(count - anchor) >= 8)
			{
				anchor = count;
				stillSince = now;
			}
			const uint32_t stillFor = now - stillSince;
			const bool traveled = abs(count - startCount) >= 100;
			if ((traveled && stillFor >= 10) || (!traveled && stillFor >= 200))
			{
				stopColumnHoming();
				DebugPrint("Column %s %ld counts in %lu ms\n", up ? "up" : "down", count - startCount,
					now - started);
				return true;
			}
			delay(10);
		}
	}

	bool Luke::saveColumnCalibration()
	{
		float scale = fabsf(float(_dcMotor.encoder.getCount())) / parameters.movableZDistance;
		if (!std::isfinite(scale) || scale < 1)
		{
			strcpy(lastError, "Column calibration failed: encoder did not measure travel");
			return false;
		}
		_dcMotor.pulsesPerMM = scale;
		Preferences preferences;
		preferences.begin("lukeStorage", false);
		preferences.putFloat("pulsesPerMM", scale);
		preferences.putBool("calibDC", true);
		preferences.end();
		return true;
	}

	bool Luke::homeColumn(bool calibrate)
	{
		if (!handColumnClearance() || !_servo.prepareGripHoming()) return false;
		_dcMotor.pidEnable = false;
		delay(20);
		if (calibrate)
		{
			if (!seekColumnEnd(true)) return false;
			_dcMotor.encoder.clearCount();
			delay(100);
		}
		if (!seekColumnEnd(false)) return false;
			delay(100);
		if (calibrate && !saveColumnCalibration()) return false;
		_dcMotor.encoder.clearCount();
		_dcMotor.leadScrewDisplacement = 0;
		_dcMotor.targetPulses = 0;
		_dcMotor.lockCurrentPosition();
		_dcMotor.stalled = false;
		_dcMotor.pidEnable = true;
		DebugPrint("Luke::begin column home done, pulsesPerMM=%.2f\n", _dcMotor.pulsesPerMM);
		return true;
	}

	const char *Luke::columnError() const
	{
		return _dcMotor.stalled
			? "Column stalled. Remove the obstacle, empty the gripper, then /release: the column is homed again"
			: "Column PID unavailable: home or calibrate column first";
	}

	// Runs in the motion task, so nothing else uses the motor bus. Each part has its own time limit.
	void Luke::rehomeColumn()
	{
		esp_task_wdt_delete(nullptr);
		_rehoming = true;
		ledStrip(255, 128, 0, LEDMode::BLINK);
		const bool ready = homeColumn(false) && parkHomedPose();
		if (ready)
			ledStrip(255, 255, 255);
		else
		{
			homingStopped();
			if (!lastError[0]) snprintf(lastError, sizeof(lastError), "%s", _servo.getLastError());
			_dcMotor.pidEnable = false;
			_dcMotor.stalled = true;
			ledStrip(255, 0, 0, LEDMode::BLINK);
		}
		_rehoming = false;
		_initialized.store(true);
		_busy.store(false);
		esp_task_wdt_add(nullptr);
	}

	bool Luke::identifyGripper()
	{
		gripperType = _servo.identifyGripper();
		parameters.updateGripperType(gripperType);
		return gripperType != GripperType::NO_GRIPPER;
	}

	bool Luke::calibrateGripper()
	{
		_busy.store(true);
		const bool calibrated = _servo.calibrateGripper();
		_busy.store(false);
		if (!calibrated)
		{
			snprintf(lastError, sizeof(lastError), "%s", _servo.getLastError());
			return false;
		}
		return true;
	}

	void Luke::updateAcceleration()
	{
		if (!_servo.updateAcceleration())
		{
			snprintf(lastError, sizeof(lastError), "%s", _servo.getLastError());
			ledStrip(255, 0, 0, LEDMode::BLINK);
		}
	}

	void Luke::updateDCSpeed() { _dcMotor.updateSpeed(); }

	uint8_t Luke::getDetectedMotorCount() const
	{
		return _lukeTaskHandle ? __builtin_popcount(unsigned(_availableMask.load()))
													 : _servo.numberOfServos;
	}

	bool Luke::isMotorDetected(byte id) const
	{
		return id >= 1 && id <= 6 &&
			(_lukeTaskHandle ? (_availableMask.load() & (1 << (id - 1))) : _servo.detected[id - 1]);
	}

	bool Luke::ledsInitialized() const { return _ledsInitialized; }

	bool Luke::isJointAngleValid(byte id, float angle) const
	{
		if (!_servo.calibServos || !isMotorDetected(id) || !isfinite(angle)) return false;
		const auto &servo = _servo.servoInfo[id - 1];
		if (servo.minPosition >= servo.maxPosition) return false;
		if (id == 6) return angle >= 0 && angle <= 100;
		const float origin = id == 4 ? Constants::SERVO_4_HOME_POSITION : servo.centerPosition;
		const float position = origin - angle * DEGREE_TO_STS_SCALE;
		return position >= servo.minPosition && position <= servo.maxPosition;
	}

	// Rounded inwards, so that isJointAngleValid accepts the values themselves.
	void Luke::writeJointLimits(JsonObject object) const
	{
		for (unsigned index = 0; index < 5; ++index)
		{
			const auto &servo = _servo.servoInfo[index];
			if (!_servo.calibServos || !_servo.detected[index] || servo.minPosition >= servo.maxPosition) continue;
			const float origin =
				index == WRIST_PITCH_INDEX ? Constants::SERVO_4_HOME_POSITION : servo.centerPosition;
			auto limit = object[String("j") + String(index + 1)].to<JsonObject>();
			limit["min"] = ceilf((origin - servo.maxPosition) / DEGREE_TO_STS_SCALE * 100) / 100;
			limit["max"] = floorf((origin - servo.minPosition) / DEGREE_TO_STS_SCALE * 100) / 100;
		}
	}

	void Luke::setupLEDS()
	{
		_ledsInitialized = strip.begin();
		strip.setBrightness(100);
		ledStrip(255, 255, 0, LEDMode::BLINK);
	}

	void Luke::ledStrip(int red, int green, int blue, LEDMode mode)
	{
		_ledSetting.store(
			uint32_t(red) | (uint32_t(green) << 8) | (uint32_t(blue) << 16) | (uint32_t(mode) << 24));
		ledColor[0] = red;
		ledColor[1] = green;
		ledColor[2] = blue;
		ledMode = mode;
		_step = 0;
		_latLedUpdate = millis();
		strip.fill(strip.Color(red, green, blue), 0, LED_COUNT);
		strip.show();
	}

	void Luke::colorSnapshot(JsonObject color) const
	{
		const uint32_t setting = _ledSetting.load();
		static const char *modes[] = {
			"solid", "blink", "white_swap", "rgb_slow", "rgb_fast", "rgbw_slow", "rgbw_fast"};
		color["r"] = setting & 255;
		color["g"] = (setting >> 8) & 255;
		color["b"] = (setting >> 16) & 255;
		color["mode"] = modes[(setting >> 24) <= 6 ? setting >> 24 : 0];
	}

	LEDMode Luke::parseModeString(const String &modeStr)
	{
		if (modeStr == "blink") return LEDMode::BLINK;
		if (modeStr == "white_swap") return LEDMode::WHITE_SWAP;
		if (modeStr == "rgb_slow") return LEDMode::RGB_SLOW;
		if (modeStr == "rgb_fast") return LEDMode::RGB_FAST;
		if (modeStr == "rgbw_slow") return LEDMode::RGBW_SLOW;
		if (modeStr == "rgbw_fast") return LEDMode::RGBW_FAST;
		return LEDMode::SOLID;
	}

	void Luke::updateLEDs()
	{
		if (ledMode == LEDMode::SOLID) return;
		const unsigned long now = millis();
		const unsigned long interval =
			ledMode == LEDMode::RGB_FAST || ledMode == LEDMode::RGBW_FAST ? 250 : 500;
		if (now - _latLedUpdate < interval) return;
		_latLedUpdate = now;
		uint8_t red = ledColor[0], green = ledColor[1], blue = ledColor[2];
		if (ledMode == LEDMode::BLINK || ledMode == LEDMode::WHITE_SWAP)
		{
			if (_step == 0) red = green = blue = ledMode == LEDMode::BLINK ? 0 : 255;
			_step = (_step + 1) % 2;
		}
		else
		{
			const uint8_t colors[][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
			red = colors[_step][0];
			green = colors[_step][1];
			blue = colors[_step][2];
			_step =
				(_step + 1) % (ledMode == LEDMode::RGBW_SLOW || ledMode == LEDMode::RGBW_FAST ? 4 : 3);
		}
		strip.fill(strip.Color(red, green, blue), 0, LED_COUNT);
		strip.show();
	}

	void Luke::fanControl(FanState state)
	{
		digitalWrite(Pins::FAN_CONTROL, (uint8_t)(state));
		fanState = state;
	}

	void Luke::lukeTaskWrapper(void *parameters)
	{
		auto *robot = static_cast<Luke *>(parameters);
		esp_task_wdt_add(nullptr);
		for (;;)
		{
			esp_task_wdt_reset();
			robot->motionTick();
			if (robot->_homeColumnPending.exchange(false)) robot->rehomeColumn();
			robot->gamepadUpdate();
			vTaskDelay(pdMS_TO_TICKS(25));
		}
	}

	static float normalizeStick(int raw, int deadzone = 3)
	{
		if (abs(raw) <= deadzone) return 0.0f;
		return (raw > 0 ? 1.0f : -1.0f) * float(abs(raw) - deadzone) / float(100 - deadzone);
	}

	// The button must go down after the stop and stay down for 2 seconds, a short press is an accident.
	void Luke::releaseByGamepad(bool pressed)
	{
		if (!pressed || !needsRelease())
		{
			_releaseArmed = !pressed;
			_releaseSince = millis();
		}
		else if (_releaseArmed && millis() - _releaseSince >= 2000)
		{
			_releaseArmed = false;
			release();
		}
	}

	void Luke::gamepadUpdate()
	{
		_gamepad.update();
		if (!_gamepad.isConnected()) return releaseByGamepad(false);
		const auto &s = _gamepad.getState();
		handleTeachButtons(s);
		static bool prevL3 = false, prevSelect = false;
		static bool cartesian = true;
		if (s.selectButton && !prevSelect)
		{
			cartesian = !cartesian;
			ledStrip(cartesian ? 255 : 0, 255, cartesian ? 255 : 128);
		}
		prevSelect = s.selectButton;
		if (s.leftStickButton && !prevL3) flipArmElbow();
		prevL3 = s.leftStickButton;
		const float rx = normalizeStick(s.rightStickX), ry = normalizeStick(s.rightStickY);
		const float lx = -normalizeStick(s.leftStickY), ly = normalizeStick(s.leftStickX);
		const float x = cartesian ? lx : 0.0f;
		const float y = cartesian ? ly : 0.0f;
		const float z = !s.leftBumper ? ry : 0.0f;
		const float base = !cartesian ? lx : 0.0f;
		const float arm = !cartesian ? ly : 0.0f;
		const float roll = !s.leftBumper ? rx : 0.0f;
		const float pitch = s.leftBumper ? ry : 0.0f;
		const float yaw = s.leftBumper ? rx : 0.0f;
		const float grip = s.rightTrigger > 0 ? 1.0f : (s.leftTrigger > 0 ? -1.0f : 0.0f);
		const bool active = x || y || z || base || arm || roll || pitch || yaw || grip;
		releaseByGamepad(s.startButton && !active);
		static bool wasActive = false;
		if (active || wasActive)
		{
			execute(Motion("Gamepad", {Command::gamepad(x, y, z, base, arm,
				roll, pitch, yaw, grip, 100.0f, cartesian)}), MotionMode::Replace);
			wasActive = active;
		}
	}
} // namespace lukeRobot
