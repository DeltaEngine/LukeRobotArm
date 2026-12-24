#pragma once
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <functional>

// One client at a time may change something. POST /connect gives it a token, every call that changes something needs it:
// Authorization: Bearer <token>. The connection ends with POST /disconnect, 5 minutes after the last call of the client
// and at every restart. With {"halt_after": seconds} at /connect the device also halts when the client gives no sign of
// life for so long: any call with the token is one. The connection stays, so the client can go on after a short gap.
// Web pages may connect only from the website, from this computer and from the device itself.
// Added behind OwnNames, this refuses a call before its body arrives. The same file is in the robot and the vision module.
class Connection : public AsyncWebHandler
{
public:
	struct Device
	{
		std::function<bool(AsyncWebServerRequest *request)> needsToken;
		// Work that goes on without calls. As long as it is true the connection stays.
		std::function<bool()> busy;
		// Nothing the client has started may go on.
		std::function<void()> halt;
	};
	Connection(AsyncWebServer &server, Device device);
	// page is the Origin a browser sends, empty for programs.
	static bool allows(const String &page, const String &host);
	bool canHandle(AsyncWebServerRequest *request) const override;
	void handleRequest(AsyncWebServerRequest *request) override;
	void handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t length, size_t index, size_t total) override;
	void loop();
	// Ends the connection of any client, for the button on the device.
	void drop();
	void show(AsyncWebServerRequest *request, JsonObject status);

private:
	static constexpr uint32_t ExpiresAfter = 300000;
	const Device _device;
	const SemaphoreHandle_t _lock = xSemaphoreCreateMutex();
	String _token;
	uint32_t _since = 0, _lastCall = 0, _lastSign = 0, _lastLook = 0, _haltAfter = 0;
	bool _isHalted = false;
	bool isRefused(AsyncWebServerRequest *request) const;
	bool hasToken(AsyncWebServerRequest *request) const;
	void connect(AsyncWebServerRequest *request);
	void hear();
	void disconnect(AsyncWebServerRequest *request);
	void end();
};
