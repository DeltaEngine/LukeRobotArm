#pragma once
#include <ESPAsyncWebServer.h>
#include <Preferences.h>
#include <atomic>
#include <functional>

// http://<address>/update: a page to upload a new firmware. The same file is in Robot and Camera.
// Without the page: curl --data-binary @firmware.bin -H "Content-Type: application/octet-stream"
//   -H "X-Update-Password: ..." http://<address>/update
class UpdatePage
{
public:
	// Why no update can begin now, nullptr if it can. begins is false when the page only asks.
	using Check = std::function<const char *(bool begins)>;
	void begin(AsyncWebServer &server, Check refuse = nullptr, std::function<void()> brokenOff = nullptr);
	// Restarts after an update, and reads the command below unless somebody else reads the serial port.
	void loop(bool readSerial = true);
	// Over USB only: "clear update password". The next update sets a new one.
	static bool command(const String &line);

private:
	struct Answer
	{
		int code;
		String text;
	};
	static constexpr size_t HeadLength = 36;
	Check _refuse;
	std::function<void()> _brokenOff;
	AsyncWebServerRequest *_upload = nullptr;
	Answer _failure{0, ""};
	uint8_t _head[HeadLength];
	size_t _size = 0;
	bool _writing = false;
	unsigned _wrongPasswords = 0;
	uint32_t _lastWrong = 0;
	std::atomic<uint32_t> _restartAt{0};
	String _line;
	Answer checkRequest(AsyncWebServerRequest *request, size_t size);
	void receive(AsyncWebServerRequest *request, uint8_t *data, size_t length, size_t index, size_t total);
	void start();
	void write(uint8_t *data, size_t length);
	void finish(AsyncWebServerRequest *request);
	void breakOff();
	void sendPage(AsyncWebServerRequest *request);
};
