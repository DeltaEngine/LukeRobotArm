#pragma once
#include "constants.h"
#include "STSServoDriver.h"
#include "Preferences.h"
#include "parameterConfig.h"
#include <esp_system.h>
#include <atomic>
namespace lukeRobot
{
	using namespace Constants;
	class Servo
	{
	private:
		Preferences _preferences;
		Parameters *_params;
		bool _serialInitialized = false;
		char _error[128] = {};
		bool waitForServotoStop(byte id);
		bool stopFailedServo(byte id);
		bool mayMove();
		bool _baseStored = false, _baseRight = false;
		float _baseReading = NAN;
		bool prepareWristBaseHoming();
		bool configureCalibration(unsigned index);
		bool applyCalibrationOffset(unsigned index);
		bool calibrateOffsetedHome(unsigned index);
		bool calibrateCenteredHome(unsigned index);
		bool calibrateServo(unsigned index);
		bool configureBaseRange();
		bool foldArmForHoming();
		bool loadServoCalibration(unsigned index);
	public:
		Servo(Parameters *params);
		bool calibServos;
		std::atomic<bool> stopped{false};
		uint8_t numberOfServos = 0;
		bool detected[Constants::MAX_NUMBER_OF_SERVOS] = {};
		STSServoDriver servos;
		struct ServoParameters
		{
			uint8_t servoId;
			int16_t currentPosition;
			int16_t minPosition;
			int16_t maxPosition;
			int16_t centerPosition;
			int16_t offset;
		};
		ServoParameters servoInfo[Constants::MAX_NUMBER_OF_SERVOS] = {};
		bool begin();
		GripperType identifyGripper();
		bool serial2Setup();
		float readPosition(byte id);
		bool moveJoint(byte id, int position, int speed = -1);
		bool moveJoints(byte numberofServos, byte id[], int position[], int speed[]);
		const char *getLastError() const { return _error[0] ? _error : servos.getLastError(); }
		/**
		 * @brief Find the servo center position by moving it to its limits and calculating the
		 * midpoint.
		 */
		bool calibrateServos();
		bool calibrateGripper();
		bool homeBaseServo();
		bool prepareGripHoming(bool columnCalibrate = true);
		bool updateAcceleration();
		void haltAll(bool withBase = true);
		bool recoverBase();
		float basePosition(float reading);
		void rememberBase(float position);
		void rememberBaseTarget(int target);
		bool storeBase();
		void forgetStoredBase();
		bool baseKnown = false, slow = false;
		float baseNow = NAN;
	};
} // namespace lukeRobot
