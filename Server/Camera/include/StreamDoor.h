#pragma once
#include <esp_http_server.h>
#include "Connection.h"
#include "OwnNames.h"

// The picture stream on port 81 is another web server. A foreign web page must not see the room, so this checks the same
// names and pages as OwnNames and Connection. A header that is too long for the buffer is foreign as well.
static String streamHeader(httpd_req_t *request, const char *name)
{
	char text[128] = {};
	httpd_req_get_hdr_value_str(request, name, text, sizeof(text));
	return text;
}

// The page that may read the pictures, empty for the module itself and for programs. False when it is refused.
static bool openStream(httpd_req_t *request, String &page)
{
	const String host = streamHeader(request, "Host");
	page = streamHeader(request, "Origin");
	const int name = int(host.length()) - 3;
	// Its own page /picture comes from port 80
	const bool isOwnPage = name > 0 && host.substring(name, host.length()) == ":81" && Connection::allows(page, host.substring(0, name));
	return OwnNames({WiFi.getHostname()}).isOwn(host) && (isOwnPage || Connection::allows(page, host));
}
