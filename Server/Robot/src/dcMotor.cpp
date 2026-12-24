#include "dcMotor.h"
#include <esp_task_wdt.h>
namespace lukeRobot
{
	using namespace Constants;
	DcMotor::DcMotor(Parameters *params) : _params(params) {}

	void DcMotor::begin()
	{
		pinMode(Pins::CURRENT_READING, INPUT);
		pinMode(Pins::MOTOR_FAULT, INPUT_PULLUP);
		pinMode(Pins::MOTOR_PWM, OUTPUT);
		pinMode(Pins::MOTOR_SLEEP, OUTPUT);
		pinMode(Pins::MOTOR_DIRECTION, OUTPUT);
		encoder.attachFullQuad(Pins::ENCODER_A, Pins::ENCODER_B);
		encoder.clearCount();
		setupPIDTask();
	}

	void DcMotor::updateSpeed() { dcSpeedFactor = _params->dcSpeedFactor; }

	void DcMotor::setupPIDTask()
	{
		xTaskCreatePinnedToCore(calculatePIDWrapper, "PID_Task", 4096, this, 1, &PIDTask, 1);
	}

	void DcMotor::calculatePIDWrapper(void *parameter)
	{
		static_cast<DcMotor *>(parameter)->calculatePID();
	}

	void DcMotor::updateMovement(long pulseDelta, int &idleSamples)
	{
		if (pulseDelta >= 3)
		{
			idleSamples = 0;
			isDcMoving = true;
		}
		else
		{
			if (idleSamples < 10) ++idleSamples;
			if (idleSamples >= 10) isDcMoving = false;
		}
	}

	float DcMotor::pidPower(long error, long previousError, long &integral)
	{
		long derivative = error - previousError;
		if (abs(error) < 50)
			integral += error;
		else
			integral = 0;
		float power = PID_KP * error + PID_KI * integral + PID_KD * derivative;
		int maximum = 255 * dcSpeedFactor * userSpeedFactor;
		if (maximum < 50) maximum = 50;
		if (power > maximum) power = maximum;
		if (power < -maximum) power = -maximum;
		return power;
	}

	bool DcMotor::checkStall(long error, long pulseDelta, int &samples)
	{
		if (abs(error) > 20 && currentValueFast() > 4)
		{
			if (pulseDelta < 5)
				++samples;
			else
				samples = 0;
			if (samples >= 15)
			{
				pidEnable = false;
				faulted = true;
				samples = 0;
				Serial.println("DC Motor Stalled! Please check the motor and try again.");
				return true;
			}
		}
		else
			samples = 0;
		return false;
	}

	void DcMotor::driveMotor(float power)
	{
		if (power > 0 || power < 0)
		{
			digitalWrite(Pins::MOTOR_SLEEP, HIGH);
			digitalWrite(Pins::MOTOR_DIRECTION, power > 0 ? HIGH : LOW);
			analogWrite(Pins::MOTOR_PWM, abs(power));
		}

		else
			analogWrite(Pins::MOTOR_PWM, 0);
	}

	void DcMotor::holdPosition(
		long pulses, long pulseDelta, long &previousError, long &integral, int &stallSamples)
	{
		long error = targetPulses - pulses;
		float power = pidPower(error, previousError, integral);
		if (checkStall(error, pulseDelta, stallSamples))
		{
			power = 0;
			integral = 0;
		}
		if (abs(error) <= 12)
		{
			power = 0;
			integral = 0;
		}
		else
		{
			if (power > 0 && power < 50) power = 50;
			if (power < 0 && power > -50) power = -50;
		}
		faulted = digitalRead(Pins::MOTOR_FAULT) == LOW ? true : false;
		driveMotor(power);
		previousError = error;
	}

	void DcMotor::calculatePID()
	{
		long previousError = 0, integral = 0, lastPulses = 0;
		int stallSamples = 0, idleSamples = 0;
		esp_task_wdt_add(nullptr);
		for (;;)
		{
			esp_task_wdt_reset();
			long pulses = encoder.getCount();
			long pulseDelta = abs(pulses - lastPulses);
			lastPulses = pulses;
			updateMovement(pulseDelta, idleSamples);
			if (_dcMode == DcMode::DIRECT_PWM)
				updateDisplacement();
			else if (!pidEnable)
			{
				previousError = 0;
				integral = 0;
				stallSamples = 0;
			}

			else
				holdPosition(pulses, pulseDelta, previousError, integral, stallSamples);
			vTaskDelay(pdMS_TO_TICKS(10));
		}
	}

	void DcMotor::updateDisplacement()
	{
		if (pulsesPerMM > 0.0f) leadScrewDisplacement = (float)encoder.getCount() / pulsesPerMM;
	}

	void DcMotor::setDirectPWM(int pwm)
	{
		_dcMode = DcMode::DIRECT_PWM;
		bool direction = pwm >= 0;
		analogWrite(Pins::MOTOR_PWM, constrain(abs(pwm * 1.27), 0, 255));
		digitalWrite(Pins::MOTOR_DIRECTION, direction);
		updateDisplacement();
	}

	void DcMotor::lockCurrentPosition()
	{
		if (_dcMode == DcMode::DIRECT_PWM)
		{
			targetPulses = encoder.getCount();
			_dcMode = DcMode::HOLD_PID;
		}
		updateDisplacement();
	}

	bool DcMotor::dcUpDown(float mm, bool dir, float speed)
	{
		if (dir)
		{
			leadScrewDisplacement -= mm;
		}
		else
		{
			leadScrewDisplacement += mm;
		}
		userSpeedFactor = speed;
		targetPulses = leadScrewDisplacement * pulsesPerMM;
		return true;
	}

	float DcMotor::currentValueFast()
	{
		int raw = analogRead(Pins::CURRENT_READING);
		return ((raw * (3.3 / 4095.0)) / (1.2 * 0.450));
	}

	float DcMotor::currentValue()
	{
		const int samples = 500;
		long totalMilliVolts = 0;
		for (int sample = 0; sample < samples; sample++)
		{
			totalMilliVolts += analogReadMilliVolts(Pins::CURRENT_READING);
			delayMicroseconds(17 + ((sample * 29) % 83));
		}
		float avgVolts = (totalMilliVolts / (float)samples) / 1000.0f;
		return (avgVolts / (1.2f * 0.450f));
	}

	float DcMotor::currentZ()
	{
		updateDisplacement();
		return BASE_HEIGHT + (LEAD_SCREW_DISTANCE + leadScrewDisplacement) * cos(20 * PI / 180) -
			_params->gripperHeight;
	}
} // namespace lukeRobot
