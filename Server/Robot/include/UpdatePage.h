#pragma once
#include <ESPAsyncWebServer.h>
#include <atomic>
#include <functional>

// http://<address>/update: a page to upload a new firmware. The same file is in Robot and Camera.
// Needs the token of /connect, the page asks for it itself. README.md says how it goes without the page.
class UpdatePage
{
public:
	// Why no update can begin now, nullptr if it can. begins is false when the page only asks.
	using Check = std::function<const char *(bool begins)>;
	void begin(AsyncWebServer &server, Check refuse = nullptr, std::function<void()> brokenOff = nullptr);
	// Restarts after an update.
	void loop();
	bool running() const { return _upload || _restartAt.load(); }

private:
	struct Answer
	{
		int code;
		String text;
	};
	static constexpr size_t HeadLength = 36;
	Check _refuse;
	std::function<void()> _brokenOff;
	std::atomic<AsyncWebServerRequest *> _upload{nullptr};
	Answer _failure{0, ""};
	uint8_t _head[HeadLength];
	size_t _size = 0;
	bool _writing = false;
	std::atomic<uint32_t> _restartAt{0};
	Answer checkRequest(AsyncWebServerRequest *request, size_t size);
	void receive(AsyncWebServerRequest *request, uint8_t *data, size_t length, size_t index, size_t total);
	void start();
	void write(uint8_t *data, size_t length);
	void finish(AsyncWebServerRequest *request);
	void breakOff();
	void sendPage(AsyncWebServerRequest *request);
};
