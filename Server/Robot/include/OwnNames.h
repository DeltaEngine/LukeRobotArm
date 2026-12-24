#pragma once
#include <ESPAsyncWebServer.h>
#include <WiFi.h>
#include <initializer_list>
#include <vector>

// Somebody can point the name of a foreign web page at this device. The browser then takes the page for one of the
// device and lets it do everything. Added as the first handler, this refuses such a request before its body arrives.
// Programs that send no name are not web pages and still work. The same file is in the robot and the vision module.
class OwnNames : public AsyncWebHandler
{
public:
	OwnNames(std::initializer_list<String> names) : names(names) {}
	bool canHandle(AsyncWebServerRequest *request) const override { return !isOwn(request->host()); }
	void handleRequest(AsyncWebServerRequest *request) override
	{
		request->send(403, "application/json", "{\"error\":\"Open this as http://" + names[0] + ".local or http://" +
			WiFi.localIP().toString() + "\"}");
	}

	bool isOwn(String host) const
	{
		const int port = host.indexOf(':');
		if (port >= 0) host = host.substring(0, port);
		if (!host.length() || host == WiFi.localIP().toString()) return true;
		for (const String &name : names)
			if (host.equalsIgnoreCase(name) || host.equalsIgnoreCase(name + ".local")) return true;
		return false;
	}

private:
	const std::vector<String> names;
};
