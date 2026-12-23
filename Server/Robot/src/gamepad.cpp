#include "gamepad.h"
Gamepad::Gamepad() {}

void Gamepad::deviceConnected(const EspUsbHostDeviceInfo &device)
{
	_vid = device.vid;
	_pid = device.pid;
	_connectSettleTimer = millis();
	_connectionPending = true;
	_status = ControllerStatus::CONNECTED;
	Serial.printf("Device connected: VID=0x%04X, PID=0x%04X\n", _vid, _pid);
	if (device.vid == 0x054c && device.pid == 0x0268)
	{
		_needsWakeup = true;
		_wakeupAddress = device.address;
		_status = ControllerStatus::NEEDS_WAKEUP;
		_stateTimer = millis();
	}
}

void Gamepad::deviceDisconnected()
{
	_vid = 0;
	_pid = 0;
	_wakeupAddress = 0;
	_needsWakeup = false;
	_connectionPending = false;
	_status = ControllerStatus::DISCONNECTED;
	gamepadState = GamepadState();
}

void Gamepad::parseInput(const uint8_t *data, size_t length)
{
	if (_status != ControllerStatus::READY || _connectionPending || !data) return;
	if (_vid == 0x046d && _pid == 0xc218)
		parseLogitech(data, length, gamepadState);
	else if (_vid == 0x054c && _pid == 0x0268)
		parsePS3(data, length, gamepadState);
	else if (_vid == 0x0810 && _pid == 0x0001)
		parseUniversal(data, length, gamepadState);
}

bool Gamepad::begin()
{
	_usb.onDeviceConnected([this](const EspUsbHostDeviceInfo &device) { deviceConnected(device); });
	_usb.onDeviceDisconnected([this](const EspUsbHostDeviceInfo &) { deviceDisconnected(); });
	_usb.onHIDInput([this](const auto &event) { parseInput(event.data, event.length); });
	periph_module_reset(PERIPH_USB_MODULE);
	EspUsbHostConfig usbConfig;
	usbConfig.taskCore = 0;
	usbConfig.taskStackSize = 16384;
	delay(200);
	return _usb.begin(usbConfig);
}

void Gamepad::end()
{
	_usb.end();
	delay(100);
	usb_host_uninstall();
	_status = ControllerStatus::DISCONNECTED;
	gamepadState = GamepadState();
}

void Gamepad::parseUniversal(const uint8_t *data, size_t len, GamepadState &out)
{
	if (data == nullptr || len < 8) return;
	out.rightStickX = map(data[1], 0, 255, -100, 100);
	out.rightStickY = map(data[2], 0, 255, 100, -100);
	out.leftStickX = map(data[3], 0, 255, -100, 100);
	out.leftStickY = map(data[4], 0, 255, 100, -100);
	uint8_t dpadHat = data[5] & 0x0F;
	out.dpadUp = (dpadHat == 0 || dpadHat == 1 || dpadHat == 7);
	out.dpadRight = (dpadHat == 1 || dpadHat == 2 || dpadHat == 3);
	out.dpadDown = (dpadHat == 3 || dpadHat == 4 || dpadHat == 5);
	out.dpadLeft = (dpadHat == 5 || dpadHat == 6 || dpadHat == 7);
	uint8_t face = (data[5] & 0xF0) >> 4;
	out.buttonNorth = (face & 0x01);
	out.buttonEast = (face & 0x02);
	out.buttonSouth = (face & 0x04);
	out.buttonWest = (face & 0x08);
	out.selectButton = (data[6] & 0x10) != 0;
	out.startButton = (data[6] & 0x20) != 0;
	out.homeButton = (data[6] & 0x30) != 0;
	out.leftStickButton = (data[6] & 0x40) != 0;
	out.rightStickButton = (data[6] & 0x80) != 0;
	uint8_t triggers = data[6] & 0x0F;
	out.leftBumper = (triggers & 0x01) != 0;
	out.rightBumper = (triggers & 0x02) != 0;
	out.leftTrigger = (triggers & 0x04) != 0 ? 1 : 0;
	out.rightTrigger = (triggers & 0x08) != 0 ? 1 : 0;
}

void Gamepad::parseLogitech(const uint8_t *data, size_t len, GamepadState &out)
{
	if (data == nullptr || len < 8) return;
	out.leftStickX = map(data[0], 0, 255, -100, 100);
	out.leftStickY = map(data[1], 0, 255, 100, -100);
	out.rightStickX = map(data[2], 0, 255, -100, 100);
	out.rightStickY = map(data[3], 0, 255, 100, -100);
	uint8_t dpadHat = data[4] & 0x0F;
	out.dpadUp = (dpadHat == 0 || dpadHat == 1 || dpadHat == 7);
	out.dpadRight = (dpadHat == 2 || dpadHat == 1 || dpadHat == 3);
	out.dpadDown = (dpadHat == 4 || dpadHat == 3 || dpadHat == 5);
	out.dpadLeft = (dpadHat == 6 || dpadHat == 5 || dpadHat == 7);
	uint8_t face = (data[4] & 0xF0) >> 4;
	out.buttonWest = (face & 0x01);
	out.buttonSouth = (face & 0x02);
	out.buttonEast = (face & 0x04);
	out.buttonNorth = (face & 0x08);
	out.selectButton = (data[5] & 0x10) != 0;
	out.startButton = (data[5] & 0x20) != 0;
	out.leftStickButton = (data[5] & 0x40) != 0;
	out.rightStickButton = (data[5] & 0x80) != 0;
	uint8_t triggers = data[5] & 0x0F;
	out.leftBumper = (triggers & 0x01) != 0;
	out.rightBumper = (triggers & 0x02) != 0;
	out.leftTrigger = (triggers & 0x04) != 0 ? 1 : 0;
	out.rightTrigger = (triggers & 0x08) != 0 ? 1 : 0;
}

void Gamepad::parsePS3(const uint8_t *data, size_t len, GamepadState &out)
{
	if (data == nullptr || len < 20) return;
	out.leftStickX = map(data[6], 0, 255, -100, 100);
	out.leftStickY = map(data[7], 0, 255, 100, -100);
	out.rightStickX = map(data[8], 0, 255, -100, 100);
	out.rightStickY = map(data[9], 0, 255, 100, -100);
	out.selectButton = (data[2] & 0x01) != 0;
	out.leftStickButton = (data[2] & 0x02) != 0;
	out.rightStickButton = (data[2] & 0x04) != 0;
	out.startButton = (data[2] & 0x08) != 0;
	out.dpadUp = (data[2] & 0x10) != 0;
	out.dpadRight = (data[2] & 0x20) != 0;
	out.dpadDown = (data[2] & 0x40) != 0;
	out.dpadLeft = (data[2] & 0x80) != 0;
	out.leftBumper = (data[3] & 0x04) != 0;
	out.rightBumper = (data[3] & 0x08) != 0;
	out.buttonNorth = (data[3] & 0x10) != 0;
	out.buttonEast = (data[3] & 0x20) != 0;
	out.buttonSouth = (data[3] & 0x40) != 0;
	out.buttonWest = (data[3] & 0x80) != 0;
	out.leftTrigger = map(data[18], 0, 255, 0, 100);
	out.rightTrigger = map(data[19], 0, 255, 0, 100);
	out.homeButton = (data[4] & 0x01) != 0;
}

bool Gamepad::isConnected() const { return _status == ControllerStatus::READY; }
const Gamepad::GamepadState &Gamepad::getState() const { return gamepadState; }

void Gamepad::update()
{
	if (_status == ControllerStatus::NEEDS_WAKEUP && _needsWakeup)
	{
		if (millis() - _stateTimer > 1000)
		{
			_needsWakeup = false;
			uint8_t ps3_activation_bytes[] = {0x42, 0x0c, 0x00, 0x00};
			bool success = _usb.sendHIDReport(0, ESP_USB_HOST_HID_REPORT_TYPE_FEATURE, 0xF4,
				ps3_activation_bytes, sizeof(ps3_activation_bytes), _wakeupAddress);
			if (success)
			{
				_status = ControllerStatus::READY;
				_connectionPending = false;
			}
			else
			{
				_needsWakeup = true;
				_stateTimer = millis();
			}
		}
	}
	if (_connectionPending && (millis() - _connectSettleTimer > 300))
	{
		_connectionPending = false;
		if (_status == ControllerStatus::CONNECTED) _status = ControllerStatus::READY;
	}
}
