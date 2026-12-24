#pragma once
#include <esp_http_server.h>
#include <atomic>

// Everybody who looks at the picture stream. The web server on port 81 lets them in, one task sends each picture to all.
class Viewers
{
public:
	static constexpr unsigned Most = 3;
	esp_err_t join(httpd_req_t *request, const char *type, const char *boundary);
	bool any() const;
	void show(const char *boundary, const uint8_t *picture, size_t size);

private:
	std::atomic<httpd_req_t *> _all[Most]{};
	void drop(std::atomic<httpd_req_t *> &viewer);
};
