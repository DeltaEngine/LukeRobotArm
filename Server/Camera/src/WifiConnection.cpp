#include "WifiConnection.h"
#include "Audio.h"
#include "debug.h"
#include "Settings.h"

Wifi wifi;
Wifi *Wifi::instance = nullptr;

// How often Luke asks again for Wi-Fi while waiting for it
static const uint32_t WIFI_REMINDER_MS = 5 * 60 * 1000;

// ESP-IDF rejects uppercase mDNS hostnames, so "Vision-*" never advertises luke-vision.
static void formatVisionHostname(char *hostname, size_t length)
{
	uint8_t macAddress[6] = {};
	Network.macAddress(macAddress);
	snprintf(hostname, length, "vision-%02x%02x%02x", macAddress[3], macAddress[4], macAddress[5]);
}

static void applyVisionHostname()
{
	char hostname[25];
	formatVisionHostname(hostname, sizeof(hostname));
	WiFi.setHostname(hostname);
}

void Wifi::init()
{
	instance = this;
	Preferences preferences;
	preferences.begin("pairing", false);
	savedRobotMac = preferences.getString("robot_mac", "");
	isPaired = (savedRobotMac.length() > 0);
	preferences.end();
	if (isPaired)
		DebugPrint("Vision paired to %s\n", savedRobotMac.c_str());
	else
		DebugPrint("Vision has no paired robot\n");
	WiFi.persistent(true);
	if (trySavedWiFi())
		isConnected = true;
	else
		searchForWiFi();
	announceDNS();
	findRobotViaMDNS();
}

bool Wifi::trySavedWiFi()
{
	WiFi.mode(WIFI_STA);
	applyVisionHostname();
	Preferences preferences;
  preferences.begin("pairing", true);
  String savedSSID = preferences.getString("wifi_ssid", WIFI_NAME);
  String savedPass = preferences.getString("wifi_pass", WIFI_PASSWORD);
  preferences.end();
	// Without pairing credentials use the network the WiFi driver remembers (WiFi.persistent, kept on the C6)
	bool driverSaved = false;
	if (savedSSID.length() == 0)
	{
		wifi_config_t conf = {};
		if (esp_wifi_get_config(WIFI_IF_STA, &conf) == ESP_OK)
			savedSSID = String((char *)conf.sta.ssid);
		driverSaved = savedSSID.length() > 0;
	}
	if (savedSSID.length() == 0)
	{
		DebugPrint("Vision has no saved WiFi\n");
		return false;
	}
	hasSavedWiFi = true;
	DebugPrint("Vision connecting to saved WiFi %s\n", savedSSID.c_str());
	if (driverSaved)
		WiFi.begin();
	else
		WiFi.begin(savedSSID.c_str(), savedPass.c_str());
	WiFi.waitForConnectResult(20000);
	if (WiFi.status() == WL_CONNECTED)
	{
		isConnected = true;
		DebugPrint("Vision WiFi %s\n", WiFi.localIP().toString().c_str());
		return true;
	}
	DebugPrint("Vision saved WiFi failed\n");
	return false;
}

void Wifi::initializeESPNow()
{
	if (esp_now_init() == ESP_OK) esp_now_register_recv_cb(Wifi::onDataRecvRequester);
}

bool Wifi::joinReceivedWiFi()
{
	DebugPrint("Vision joining %s\n", receivedSSID);
	applyVisionHostname();
	WiFi.begin(receivedSSID, receivedPass);
	if (WiFi.waitForConnectResult(10000) == WL_CONNECTED)
	{
		esp_now_deinit();
		isConnected = true;
		DebugPrint("Vision WiFi %s\n", WiFi.localIP().toString().c_str());
		speaker.speakPhrase("wifi_connected");
		Preferences preferences;
    preferences.begin("pairing", false);
    preferences.putString("wifi_ssid", receivedSSID);
    preferences.putString("wifi_pass", receivedPass);
		preferences.end();
		return true;
	}
	DebugPrint("Vision join failed\n");
	hasWiFiCredentials = false;
	WiFi.mode(WIFI_STA);
	applyVisionHostname();
	WiFi.disconnect();
	esp_wifi_set_ps(WIFI_PS_NONE);
	initializeESPNow();
	return false;
}

void Wifi::sendDiscoveryPing(uint8_t channel)
{
	const uint8_t broadcastMac[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
	esp_now_peer_info_t peerInfo = {};
	memcpy(peerInfo.peer_addr, broadcastMac, sizeof(broadcastMac));
	esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
	peerInfo.channel = channel;
	if (esp_now_is_peer_exist(broadcastMac)) esp_now_del_peer(broadcastMac);
	esp_now_add_peer(&peerInfo);
	const esp_err_t sendErr = esp_now_send(broadcastMac, (uint8_t *)&txMsg, sizeof(txMsg));
	if (sendErr != ESP_OK && channel == 1)
		DebugPrint("Vision ESP-NOW send failed: %s\n", esp_err_to_name(sendErr));
	uint32_t channelDwell = millis();
	while (millis() - channelDwell < 150 && !hasWiFiCredentials)
		delay(10);
}

void Wifi::searchForWiFi()
{
	WiFi.mode(WIFI_STA);
	applyVisionHostname();
	esp_wifi_set_ps(WIFI_PS_NONE);
	DebugPrint("Vision waiting for WiFi from Luke over ESP-NOW\n");
	initializeESPNow();
	memset(&txMsg, 0, sizeof(txMsg));
	txMsg.msgType = MSG_PING;
	txMsg.deviceType = DeviceType::VISION;
	uint32_t lastLog = millis();
	uint8_t currentChannel = 1;
	// Luke (the robot) passes its Wi-Fi on once it has it, set up in the web app
	const char *reminder = hasSavedWiFi ? "wifi_failed" : "setup_wifi";
	speaker.speakPhrase(reminder);
	uint32_t lastReminder = millis();
	while (!isConnected)
	{
		if (millis() - lastLog >= 10000)
		{
			lastLog = millis();
			DebugPrint("Vision ESP-NOW still waiting, last ping on channel %u\n", currentChannel);
		}
		if (millis() - lastReminder >= WIFI_REMINDER_MS)
		{
			lastReminder = millis();
			speaker.speakPhrase(reminder);
		}
		if (hasWiFiCredentials && joinReceivedWiFi()) return;
		sendDiscoveryPing(currentChannel);
		currentChannel = currentChannel % 13 + 1;
	}
	esp_now_deinit();
}

bool Wifi::registerVision()
{
	if (robotIP == IPAddress(0, 0, 0, 0)) return false;
	HTTPClient http;
	http.begin("http://" + robotIP.toString() + "/register_vision");
	http.setTimeout(2000);
	int code = http.GET();
	if (code != 200)
		DebugPrint("Vision register_vision -> HTTP %d\n", code);
	else
		DebugPrint("Vision registered with luke\n");
	http.end();
	return (code == 200);
}

// Robot advertises luke.local; savedRobotMac identifies pairing.
bool Wifi::findRobotViaMDNS()
{
	IPAddress resolvedIP = MDNS.queryHost("luke", 3000);
	if (resolvedIP == IPAddress(0, 0, 0, 0) && savedRobotMac.length())
	{
		String lowerHost = savedRobotMac;
		lowerHost.toLowerCase();
		resolvedIP = MDNS.queryHost(lowerHost.c_str(), 2000);
	}
	if (resolvedIP == IPAddress(0, 0, 0, 0))
	{
		DebugPrint("Vision did not resolve luke.local\n");
		return false;
	}
	robotIP = resolvedIP;
	DebugPrint("Vision found luke at %s\n", resolvedIP.toString().c_str());
	return registerVision();
}

void Wifi::announceDNS()
{
	char hostname[25];
	formatVisionHostname(hostname, sizeof(hostname));
	WiFi.setHostname(hostname);
	if (!MDNS.begin(hostname))
	{
		MDNS.end();
		if (!MDNS.begin(hostname))
		{
			DebugPrint("Vision mDNS failed for %s\n", hostname);
			return;
		}
	}
	if (!MDNS.addService("luke-vision", "tcp", 80))
		DebugPrint("Vision mDNS service luke-vision failed\n");
	else
		DebugPrint("Vision ready at %s (%s.local)\n", WiFi.localIP().toString().c_str(), hostname);
}

static void replyToPing(const uint8_t *senderMac)
{
	esp_now_peer_info_t peerInfo = {};
	memcpy(peerInfo.peer_addr, senderMac, 6);
	peerInfo.encrypt = false;
	if (!esp_now_is_peer_exist(senderMac))
	{
		esp_now_add_peer(&peerInfo);
	}
	WifiCredentialsMsg reply = {};
	reply.msgType = MSG_PONG;
	reply.deviceType = DeviceType::VISION;
	esp_now_send(senderMac, (uint8_t *)&reply, sizeof(reply));
}

void Wifi::onDataRecvRequester(
	const esp_now_recv_info_t *info, const uint8_t *incomingData, int len)
{
	if (!instance || len < sizeof(WifiCredentialsMsg)) return;
	const uint8_t *senderMac = info->src_addr;
	WifiCredentialsMsg msg;
	memcpy(&msg, incomingData, sizeof(msg));
	if (msg.deviceType != DeviceType::ROBOT) return;
	if (msg.msgType == MSG_PING)
	{
		replyToPing(senderMac);
	}
	else if (msg.msgType == MSG_CREDS || msg.msgType == 2)
	{
		strncpy(instance->receivedSSID, msg.ssid, sizeof(instance->receivedSSID) - 1);
		strncpy(instance->receivedPass, msg.password, sizeof(instance->receivedPass) - 1);
		instance->hasWiFiCredentials = true;
	}
}
