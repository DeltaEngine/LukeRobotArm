#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>

enum MessageType : uint8_t
{
	MSG_PING = 1,
	MSG_PONG = 2,
	MSG_CREDS = 3
};

enum class DeviceType : uint8_t
{
	ROBOT = 1,
	VISION = 2,
	CONVEYORBELT = 3
};

struct WifiCredentialsMsg
{
	uint8_t msgType;
	DeviceType deviceType;
	char ssid[33];
	char password[65];
};

class Wifi
{
public:
	void init();
	void announceDNS();
	// Looks up luke.local into robotIP and registers with it; StatusMonitor retries while it wasn't found
	bool findRobotViaMDNS();
	bool hasWiFiCredentials = false, isPaired = false;
	// A network was saved but didn't connect, rather than none set up yet
	bool hasSavedWiFi = false;
	String savedRobotMac = "";
	IPAddress robotIP;

private:
	static Wifi *instance;
	bool isConnected = false;
	WifiCredentialsMsg txMsg;
	char receivedSSID[33] = {0};
	char receivedPass[65] = {0};
	bool registerVision();
	bool trySavedWiFi();
	void searchForWiFi();
	void initializeESPNow();
	bool joinReceivedWiFi();
	void sendDiscoveryPing(uint8_t channel);
	static void onDataRecvRequester(
		const esp_now_recv_info_t *info, const uint8_t *incomingData, int len);
};

extern Wifi wifi;
