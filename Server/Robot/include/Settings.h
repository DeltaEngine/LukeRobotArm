#pragma once

// Leave this file as it is. Your values go into include/MySettings.h, which git ignores:
// #define WIFI_NAME "..."
// #define WIFI_PASSWORD "..."
// #define OTA_PASSWORD "..."
#if __has_include("MySettings.h")
#include "MySettings.h"
#else
#define WIFI_NAME ""
#define WIFI_PASSWORD ""
#define OTA_PASSWORD ""
#endif
