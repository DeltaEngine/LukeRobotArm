#pragma once
#include "EspUsbHost.h"
#include "driver/periph_ctrl.h"
#include "usb/usb_host.h"
enum class ControllerStatus
{
	DISCONNECTED,
	CONNECTED,
	NEEDS_WAKEUP,
	READY
};
class Gamepad
{
public:
	struct GamepadState
	{
		bool buttonSouth = false;
		bool buttonEast = false;
		bool buttonWest = false;
		bool buttonNorth = false;
		bool leftBumper = false;
		bool rightBumper = false;
		int16_t leftTrigger = 0;
		int16_t rightTrigger = 0;
		bool leftStickButton = false;
		bool rightStickButton = false;
		int16_t leftStickX = 0;
		int16_t leftStickY = 0;
		int16_t rightStickX = 0;
		int16_t rightStickY = 0;
		bool dpadUp = false;
		bool dpadDown = false;
		bool dpadLeft = false;
		bool dpadRight = false;
		bool selectButton = false;
		bool startButton = false;
		bool homeButton = false;
	};
	uint32_t _stateTimer = 0;
	volatile ControllerStatus _status = ControllerStatus::DISCONNECTED;
	GamepadState gamepadState;
	Gamepad();
	bool begin();
	void end();
	void update();
	bool isConnected() const;
	const GamepadState &getState() const;
private:
	unsigned long _connectSettleTimer = 0;
	bool _connectionPending = false;
	uint8_t _wakeupAddress = 0;
	uint16_t _vid = 0;
	uint16_t _pid = 0;
	EspUsbHost _usb;
	volatile bool _needsWakeup = false;
	void deviceConnected(const EspUsbHostDeviceInfo &device);
	void deviceDisconnected();
	void parseInput(const uint8_t *data, size_t length);
	void parseLogitech(const uint8_t *data, size_t len, GamepadState &out);
	void parsePS3(const uint8_t *data, size_t len, GamepadState &out);
	void parseUniversal(const uint8_t *data, size_t len, GamepadState &out);
};
