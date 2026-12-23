#pragma once
#include "STSServoDriver.h"
#include <Preferences.h>
#include "Luke.h"
#include "constants.h"
#include <esp_now.h>
#include <esp_wifi.h>
#include <atomic>
class WebServer;
extern String mac;
extern WebServer webServer;
extern lukeRobot::Luke luke;
enum class DeviceType : uint8_t
{
	ROBOT = 1,
	VISION = 2,
	CONVEYORBELT = 3
};
typedef struct WifiCredentialsMsg
{
	uint8_t msgType;
	DeviceType deviceType;
	char ssid[33];
	char password[65];
} WifiCredentialsMsg;
static WifiCredentialsMsg txMsg;
static WifiCredentialsMsg rxMsg;
void setupSerial1();
void setupWiFi();
void releaseSetupSerial();
void setupWebServer();
void setupOTA();
enum class VisionStatus : uint8_t
{
	IDLE,
	SEARCHING,
	FOUND,
	NOT_FOUND,
	TASK_FAILED
};
extern std::atomic<VisionStatus> visionStatus;
extern std::atomic<uint32_t> visionAddress;
void requestVisionSearch();
static void onDataRecvProvisioner(
	const esp_now_recv_info_t *info, const uint8_t *incomingData, int len);
inline void startESPNowProvisioner();
