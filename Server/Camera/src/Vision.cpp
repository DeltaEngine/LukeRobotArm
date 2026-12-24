#include "Vision.h"
#include "StreamDoor.h"
#include "WebServer.h"
#include "debug.h"

CameraParameters camParams;
static Preferences preferences;
static AsyncWebServer server(80);
WebServer webServer(server);
static httpd_handle_t stream_httpd = NULL;
jpeg_encoder_handle_t jpeg_encoder = NULL;
uint8_t* jpeg_buffer = NULL;
size_t jpeg_buffer_size = 0;
const size_t MAX_JPEG_ALLOC_SIZE = 1536 * 1024;
ESPVideoClass video;
ESPVideoCaptureDevClass capture_dev;


static esp_err_t stream_handler(httpd_req_t *req)
{
  esp_err_t res = ESP_OK;
  char part_buf[128];
  String page;
  if (!openStream(req, page))
    return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Only this module and lukerobotarm.com show the pictures");
  res = httpd_resp_set_type(req, _STREAM_CONTENT_TYPE);
  if (res != ESP_OK) return res;
  if (page.length())
	{
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", page.c_str());
    httpd_resp_set_hdr(req, "Vary", "Origin");
  }
  httpd_resp_set_hdr(req, "Cache-Control", "no-store, no-cache, must-revalidate");
  uint32_t last_frame_time = 0;
  while (true)
	{
    if (!capture_dev.isOpened() || !capture_dev.isCaptureStarted() ||
        jpeg_encoder == NULL || jpeg_buffer == nullptr)
		{
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    uint32_t now = millis();
    if (now - last_frame_time < 50)
		{
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    ESPVideoBufferClass frame = capture_dev.captureBuffer();
    if (!frame.valid())
		{
      vTaskDelay(pdMS_TO_TICKS(2));
      continue;
    }
   	uint32_t enc_width  = frame.getWidth();
   	uint32_t enc_height = frame.getHeight();
    last_frame_time = now;
    jpeg_encode_cfg_t enc_cfg = {};
    enc_cfg.width         = enc_width;
    enc_cfg.height        = enc_height;
    enc_cfg.src_type      = JPEG_ENCODE_IN_FORMAT_RGB565;
    enc_cfg.sub_sample    = JPEG_DOWN_SAMPLING_YUV420;
    enc_cfg.image_quality = 75;
    enc_cfg.pixel_reverse = false;
    uint32_t out_jpeg_size = 0;
		uint32_t t_start = millis();
    esp_err_t enc_err = jpeg_encoder_process(
      jpeg_encoder,
      &enc_cfg,
      frame.data(),
      frame.size(),
      jpeg_buffer,
      jpeg_buffer_size,
      &out_jpeg_size
    );
		static uint32_t frame_count = 0;
    if (enc_err == ESP_OK && (++frame_count % 30 == 0))
		{
      Serial.printf("[Stream Stats] Encoded Size: %u KB | HW Encode Time: %lu ms\n",
                    out_jpeg_size / 1024, millis() - t_start);
    }
    if (enc_err == ESP_OK && out_jpeg_size > 0)
		{
      res = httpd_resp_send_chunk(req, _STREAM_BOUNDARY, strlen(_STREAM_BOUNDARY));
				if (res == ESP_OK)
				{
					size_t hlen = snprintf(part_buf, sizeof(part_buf), "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", out_jpeg_size);
					res = httpd_resp_send_chunk(req, part_buf, hlen);
				}
				if (res == ESP_OK)
				{
					res = httpd_resp_send_chunk(req, (const char *)jpeg_buffer, out_jpeg_size);
				}
		}
    if (res != ESP_OK) break;
  }
  return res;
}

bool setupCameraAndEncoder()
{
	#if defined(SC2336)
	auto ignore_log ={"sccb", "sccb_i2c", "esp_video_init", "imx500", "gc2145", "mira220", "os02n10", "os04c10", "ov2710", "ov5640", "ov5647", "ov5645"};
	#elif defined(OV5647)
	auto ignore_log ={"sccb", "sccb_i2c", "esp_video_init", "imx500", "gc2145", "mira220", "os02n10", "os04c10", "ov2710", "ov5640", "ov5645"};
	#elif defined(OV9281)
	auto ignore_log ={"sccb", "sccb_i2c", "esp_video_init", "imx500", "gc2145", "mira220", "os02n10", "os04c10", "ov2710", "ov5640", "ov5645", "ov5647"};
	#endif
	for (const auto& tag : ignore_log)
	{
		esp_log_level_set(tag, ESP_LOG_NONE);
	}
  ESPVideoCamConfigClass cam_config;
  cam_config.begin((i2c_port_num_t)CAMERA_I2C_PORT, CAMERA_SCL_PIN, CAMERA_SDA_PIN);
  ESPVideoCSIConfigClass csi_config;
  csi_config.begin(cam_config);
  if (!video.begin(csi_config))
	{
    DebugPrint("[FAIL] Video CSI bus init failed.\n");
    return false;
  }
  if (!capture_dev.begin(ESP_VIDEO_MIPI_CSI_DEVICE_NAME, 3))
	{
    DebugPrint("[FAIL] Could not open capture device node.\n");
    return false;
  }
  if (!capture_dev.setFormat(ESP_VIDEO_FORMAT_RGB565))
	{
    DebugPrint("[WARN] setFormat(RGB565) returned false; using default.\n");
  }
  if (!capture_dev.startCapture())
	{
    DebugPrint("[FAIL] Could not start capture stream.\n");
    return false;
  }
  jpeg_encode_engine_cfg_t eng_cfg = {};
  eng_cfg.intr_priority = 0;
  eng_cfg.timeout_ms    = 100;
  if (jpeg_new_encoder_engine(&eng_cfg, &jpeg_encoder) != ESP_OK)
	{
    return false;
  }
  jpeg_encode_memory_alloc_cfg_t mem_cfg = {};
  mem_cfg.buffer_direction = JPEG_ENC_ALLOC_OUTPUT_BUFFER;
  jpeg_buffer = (uint8_t*)jpeg_alloc_encoder_mem(MAX_JPEG_ALLOC_SIZE, &mem_cfg, &jpeg_buffer_size);
  if (!jpeg_buffer)
	{
    return false;
  }
  DebugPrint("Camera & JPEG Encoder Ready (%dx%d RGB565 -> JPEG)\n",
                capture_dev.getWidth(), capture_dev.getHeight());
  return true;
}

void startCameraServer()
{
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 81;
  config.ctrl_port = 32769;
	config.stack_size = 10240;
  config.recv_wait_timeout = 5;
  config.send_wait_timeout = 5;
  config.lru_purge_enable = true;
  httpd_uri_t index_uri = {};
  index_uri.uri      = "/";
  index_uri.method   = http_method::HTTP_GET;
  index_uri.handler  = stream_handler;
  index_uri.user_ctx = NULL;
  if (httpd_start(&stream_httpd, &config) == ESP_OK)
	{
    httpd_register_uri_handler(stream_httpd, &index_uri);
    DebugPrint("[HTTP] Streaming server active on port 81 (/)\n");
  }
}

String serializeParameters()
{
  char jsonBuf[350];
  snprintf(jsonBuf, sizeof(jsonBuf),
    "{\"cx\":%.4f,\"cy\":%.4f,\"fx\":%.4f,\"fy\":%.4f,\"ox\":%.4f,\"oy\":%.4f,\"ang\":%.4f,\"opt_ang\":%.4f,\"d1\":%.8f,\"d2\":%.8f,\"d3\":%.8f,\"d4\":%.8f,\"d5\":%.8f}",
    camParams.cx, camParams.cy, camParams.fx, camParams.fy,
		camParams.offsetx, camParams.offsety, camParams.camera_angle, camParams.optimised_angle,
    camParams.distortion1, camParams.distortion2, camParams.distortion3, camParams.distortion4, camParams.distortion5
  );
  return String(jsonBuf);
}

void loadCameraParameters()
{
  preferences.begin("pairing", true);
  camParams.cx = preferences.getFloat("cx", 512.0);
  camParams.cy = preferences.getFloat("cy", 384.0);
  camParams.fx = preferences.getFloat("fx", 640.0);
  camParams.fy = preferences.getFloat("fy", 640.0);
  camParams.offsetx = preferences.getFloat("ox", 0.0);
  camParams.offsety = preferences.getFloat("oy", 0.0);
  camParams.camera_angle = preferences.getFloat("ang", 0.0);
  camParams.optimised_angle = preferences.getFloat("opt_ang", 0.0);
  camParams.distortion1 = preferences.getFloat("d1", 0.0);
  camParams.distortion2 = preferences.getFloat("d2", 0.0);
  camParams.distortion3 = preferences.getFloat("d3", 0.0);
  camParams.distortion4 = preferences.getFloat("d4", 0.0);
  camParams.distortion5 = preferences.getFloat("d5", 0.0);
  preferences.end();
}

void setupCamera()
{
	if (!setupCameraAndEncoder())
	{
    DebugPrint("[FAIL] Camera hardware or JPEG encoder initialization failed.");
    return ;
  }
	startCameraServer();
}

