#pragma once
#include <ESP32Encoder.h>
#include <driver/adc.h>
#include <ArduinoJson.h>
#include "constants.h"
#include "parameterConfig.h"
namespace lukeRobot
{
	enum class DcMode
	{
		HOLD_PID,
		DIRECT_PWM
	};
	class DcMotor
	{
	public:
		DcMotor(Parameters *params);
		ESP32Encoder encoder;
		TaskHandle_t PIDTask = nullptr;
		float leadScrewDisplacement = 0;
		float pulsesPerMM = 0;
		float dcSpeedFactor = 1;
		float userSpeedFactor = 1;
		volatile bool pidEnable = false;
		volatile bool faulted = false;
		volatile bool stalled = false;
		volatile bool isDcMoving = false;
		volatile long targetPulses = 0;
		volatile int motionEndCounter = 0;
		void begin();
		void updateSpeed();
		void setDirectPWM(int pwm);
		void lockCurrentPosition();
		/**
		 * @brief Move the robot in the lead screw direction by a specific distance in mm.
		 * @param mm Moves a given mm distance 20 degree inclined to the vertical.
		 * @param speed The speed at which to move the robot in the z direction (0-1).
		 * @param dir The direction to move: 0 for up (moveUp), 1 for down (moveDown).
		 * @return true if processed.
		 */
		bool dcUpDown(float mm, bool dir, float speed = 1.0f);
		float currentValue();
		float currentValueFast();
		float currentZ();
	private:
		uint16_t _currentReadingOffset = 0;
		static void calculatePIDWrapper(void *parameter);
		Parameters *_params;
		DcMode _dcMode = DcMode::HOLD_PID;
		void setupPIDTask();
		void calculatePID();
		void updateMovement(long pulseDelta, int &idleSamples);
		float pidPower(long error, long previousError, long &integral);
		bool checkStall(long error, long pulseDelta, int &samples);
		void driveMotor(float power);
		void holdPosition(
			long pulses, long pulseDelta, long &previousError, long &integral, int &stallSamples);
		void updateDisplacement();
	};
} // namespace lukeRobot
