#pragma once

#include <Arduino.h>
#include "Constants.h"
#include <Adafruit_NeoPixel.h>
#include <WiFi.h>
#include <ESP_Video.h>
#include "driver/jpeg_encode.h"
#include <Preferences.h>
#include <HTTPClient.h>
#include "esp_wifi.h"
#include "esp_http_server.h"

#define PART_BOUNDARY "esp32p4-camera-mjpeg-boundary"
static const char* _STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char* _STREAM_BOUNDARY     = "\r\n--" PART_BOUNDARY "\r\n";
static const char* _STREAM_PART         = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";


struct CameraParameters
{
  float cx;
  float cy;
  float fx;
  float fy;
  float offsetx;
  float offsety;
	float offsetz;
  float camera_angle;
  float optimised_angle;
	float yaw;
	float arm1Error;
	float arm2Error;
	float leadScrewDispError;
	float leadScrewAngleError;
  float distortion1;
  float distortion2;
  float distortion3;
  float distortion4;
  float distortion5;
};

void loadCameraParameters();
void setupCamera();
void startCameraServer();
String cameraStatus();
String serializeParameters();

class WebServer;
extern WebServer webServer;
extern CameraParameters camParams;