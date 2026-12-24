#include "Connection.h"
#include <esp_random.h>

struct Locked
{
	const SemaphoreHandle_t lock;
	Locked(SemaphoreHandle_t lock) : lock(lock) { xSemaphoreTake(lock, portMAX_DELAY); }
	~Locked() { xSemaphoreGive(lock); }
};

static void send(AsyncWebServerRequest *request, int code, const JsonDocument &answer)
{
	String text;
	serializeJson(answer, text);
	request->send(code, "application/json", text);
}

static void sendText(AsyncWebServerRequest *request, int code, const String &text)
{
	JsonDocument answer;
	answer[code == 200 ? "message" : "error"] = text;
	send(request, code, answer);
}

static String header(AsyncWebServerRequest *request, const char *name)
{
	return request->hasHeader(name) ? request->getHeader(name)->value() : String("");
}

// Programs send no Origin. A browser always names the page with a call that changes something.
bool Connection::allows(const String &page, const String &host)
{
	if (!page.length() || page == "https://lukerobotarm.com") return true;
	if (page == "http://" + host || page == "https://" + host) return true;
	for (const char *local : {"http://localhost", "http://127.0.0.1"})
		if (page == local || page.startsWith(String(local) + ":")) return true;
	return false;
}

static bool isAllowedPage(AsyncWebServerRequest *request)
{
	return Connection::allows(header(request, "Origin"), request->host());
}

static bool isPost(AsyncWebServerRequest *request, const char *url)
{
	return request->method() == HTTP_POST && request->url() == url;
}

static String minutes(uint32_t seconds)
{
	const unsigned count = seconds / 60;
	return count == 0 ? String("less than a minute") : count == 1 ? String("1 minute") : String(count) + " minutes";
}

static void allowPage(AsyncWebServerRequest *request)
{
	auto *response = request->getResponse();
	if (!response || !request->hasHeader("Origin") || !isAllowedPage(request)) return;
	response->addHeader("Access-Control-Allow-Origin", header(request, "Origin").c_str());
	response->addHeader("Vary", "Origin");
	if (request->method() != HTTP_OPTIONS) return;
	response->addHeader("Access-Control-Allow-Methods", "GET, POST");
	response->addHeader("Access-Control-Allow-Headers", "Authorization, Content-Type, X-Update-Size");
	response->addHeader("Access-Control-Max-Age", "600");
}

Connection::Connection(AsyncWebServer &server, Device device) : _device(device)
{
	server.addMiddleware(
		[this](AsyncWebServerRequest *request, ArMiddlewareNext next)
		{
			bool endedMeanwhile;
			{
				Locked locked(_lock);
				if (hasToken(request)) hear();
				// The body can arrive a while after canHandle was asked.
				endedMeanwhile = request->hasHeader("Authorization") && isRefused(request);
			}
			if (endedMeanwhile) handleRequest(request);
			else next();
			allowPage(request);
		});
}

bool Connection::hasToken(AsyncWebServerRequest *request) const
{
	return _token.length() && header(request, "Authorization") == "Bearer " + _token;
}

bool Connection::isRefused(AsyncWebServerRequest *request) const
{
	return _device.needsToken(request) && (!isAllowedPage(request) || !hasToken(request));
}

bool Connection::canHandle(AsyncWebServerRequest *request) const
{
	if (request->method() == HTTP_OPTIONS || isPost(request, "/connect") || isPost(request, "/disconnect")) return true;
	Locked locked(_lock);
	return isRefused(request);
}

void Connection::handleRequest(AsyncWebServerRequest *request)
{
	if (!isAllowedPage(request)) return sendText(request, 403, "Web pages can connect only from https://lukerobotarm.com");
	if (request->method() == HTTP_OPTIONS) return request->send(204);
	if (isPost(request, "/connect")) return connect(request);
	if (isPost(request, "/disconnect")) return disconnect(request);
	sendText(request, 401, "Connect first: POST /connect gives a token for the header Authorization: Bearer ...");
}

void Connection::handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t length, size_t index, size_t total)
{
	if (!isPost(request, "/connect") || total > 100 || index + length > total) return;
	// The request frees it by itself.
	if (!request->_tempObject) request->_tempObject = calloc(total + 1, 1);
	if (request->_tempObject) memcpy(static_cast<char *>(request->_tempObject) + index, data, length);
}

// 0 when the client does not want it, -1 when the body is wrong: nobody shall believe in a halt that does not come.
static int wantedHalt(AsyncWebServerRequest *request)
{
	if (!request->contentLength()) return 0;
	JsonDocument body;
	if (!request->_tempObject || deserializeJson(body, static_cast<const char *>(request->_tempObject))) return -1;
	if (body.is<JsonObject>() && !body.size()) return 0;
	const int seconds = body["halt_after"] | -1;
	return body.size() == 1 && seconds >= 3 && seconds <= 300 ? seconds : -1;
}

void Connection::hear()
{
	_lastCall = _lastSign = millis();
	_isHalted = false;
}

void Connection::connect(AsyncWebServerRequest *request)
{
	const int seconds = wantedHalt(request);
	if (seconds < 0) return sendText(request, 400, "The body can only be {\"halt_after\": 3 to 300 seconds}");
	JsonDocument answer;
	{
		Locked locked(_lock);
		if (_token.length() && !hasToken(request))
		{
			const uint32_t used = (millis() - _since) / 1000;
			answer["error"] = "In use for " + minutes(used) +
				". It becomes free when the other client disconnects or has not called for 5 minutes";
			answer["in_use_seconds"] = used;
		}
		else
		{
			if (!_token.length())
			{
				uint8_t random[16];
				char text[3];
				esp_fill_random(random, sizeof(random));
				for (const uint8_t part : random)
				{
					snprintf(text, sizeof(text), "%02x", part);
					_token += text;
				}
				_since = millis();
			}
			hear();
			_haltAfter = seconds;
			answer["token"] = _token;
			answer["expires_after_seconds"] = ExpiresAfter / 1000;
			answer["halt_after"] = _haltAfter;
		}
	}
	send(request, answer["token"].isNull() ? 409 : 200, answer);
}

void Connection::disconnect(AsyncWebServerRequest *request)
{
	bool connected;
	{
		Locked locked(_lock);
		connected = hasToken(request);
		if (connected) end();
	}
	sendText(request, connected ? 200 : 401, connected ? "Disconnected" : "This client is not connected");
}

void Connection::end()
{
	_token = "";
	if (_device.halt) _device.halt();
}

void Connection::drop()
{
	Locked locked(_lock);
	if (_token.length()) end();
}

void Connection::loop()
{
	if (millis() - _lastLook < 1000) return;
	_lastLook = millis();
	Locked locked(_lock);
	if (!_token.length()) return;
	if (_haltAfter && !_isHalted && millis() - _lastSign >= _haltAfter * 1000)
	{
		// Only once: the gamepad may move the arm meanwhile.
		_isHalted = true;
		if (_device.halt) _device.halt();
	}
	if (_device.busy && _device.busy()) _lastCall = millis();
	else if (millis() - _lastCall >= ExpiresAfter) end();
}

void Connection::show(AsyncWebServerRequest *request, JsonObject status)
{
	Locked locked(_lock);
	status["connected"] = _token.length() > 0;
	status["connected_seconds"] = _token.length() ? (millis() - _since) / 1000 : 0;
	status["yours"] = hasToken(request);
}
