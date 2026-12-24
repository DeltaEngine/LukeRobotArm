#include "Viewers.h"
#include <cstdio>
#include <cstring>

esp_err_t Viewers::join(httpd_req_t *request, const char *type, const char *boundary)
{
	for (auto &viewer : _all)
		if (!viewer)
		{
			httpd_resp_set_type(request, type);
			httpd_resp_set_hdr(request, "Cache-Control", "no-store, no-cache, must-revalidate");
			// Sends the headers now, their texts end with this call
			httpd_req_t *kept = nullptr;
			if (httpd_resp_send_chunk(request, boundary, strlen(boundary)) != ESP_OK ||
				httpd_req_async_handler_begin(request, &kept) != ESP_OK)
				return ESP_FAIL;
			viewer = kept;
			return ESP_OK;
		}
	httpd_resp_set_status(request, "503 Service Unavailable");
	return httpd_resp_sendstr(request, "In use: three others look at the picture already");
}

bool Viewers::any() const
{
	for (auto &viewer : _all)
		if (viewer) return true;
	return false;
}

// The boundary follows each picture at once, so a browser knows that it is complete.
// One after the other: a slow viewer slows down the others, one that takes nothing for 2 seconds is dropped.
void Viewers::show(const char *boundary, const uint8_t *picture, size_t size)
{
	char head[80];
	const int length = snprintf(head, sizeof(head), "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", unsigned(size));
	for (auto &viewer : _all)
		if (httpd_req_t *request = viewer)
			if (httpd_resp_send_chunk(request, head, length) != ESP_OK ||
				httpd_resp_send_chunk(request, reinterpret_cast<const char *>(picture), size) != ESP_OK ||
				httpd_resp_send_chunk(request, boundary, strlen(boundary)) != ESP_OK)
				drop(viewer);
}

void Viewers::drop(std::atomic<httpd_req_t *> &viewer)
{
	httpd_req_t *request = viewer;
	const httpd_handle_t server = request->handle;
	const int socket = httpd_req_to_sockfd(request);
	httpd_req_async_handler_complete(request);
	httpd_sess_trigger_close(server, socket);
	viewer = nullptr;
}
