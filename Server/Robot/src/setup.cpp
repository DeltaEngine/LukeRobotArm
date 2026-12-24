#include "debug.h"
#include "setup.h"
#include "constants.h"
#include "Settings.h"
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ESPAsyncWiFiManager.h>
#include <DNSServer.h>
#include <Arduino.h>
#include "WebServer.h"
#include "communication.h"
#include <ESPmDNS.h>
#include <mdns.h>
#include <HTTPClient.h>
#include <esp_wifi.h>
#include <cctype>
#include <cstring>
String mac = "";
lukeRobot::Luke luke;
DNSServer dns;
AsyncWebServer server(80);
WebServer webServer(luke, server);
AsyncWiFiManager wifiManager(&server, &dns);
Preferences preferences;
String savedVisionHost = "";
std::atomic<VisionStatus> visionStatus{VisionStatus::IDLE};
std::atomic<uint32_t> visionAddress{0};
static std::atomic<bool> espnowReady{false};
static std::atomic<uint32_t> espnowPackets{0};
static std::atomic<uint32_t> espnowPings{0};
static std::atomic<uint32_t> espnowRejected{0};
static volatile int espnowLastLen = 0;
static volatile int espnowLastType = -1;
static volatile int espnowLastDevice = -1;

static bool pairVision(IPAddress address, uint16_t port, const char *path, uint32_t deadline)
{
	const int32_t remaining = int32_t(deadline - millis());
	if (remaining < 100) return false;
	HTTPClient http;
	http.begin("http://" + address.toString() + ":" + String(port) + path);
	http.setConnectTimeout(min(int32_t(1000), remaining / 2));
	http.setTimeout(min(int32_t(1000), remaining / 2));
	http.addHeader("Content-Type", "text/plain");
	const int code = http.POST(mac);
	String body = code > 0 ? http.getString() : String();
	http.end();
	if (code != 200)
	{
		Serial.printf("Vision %s%s -> HTTP %d%s%s\n", address.toString().c_str(), path, code,
			body.length() ? " " : "", body.c_str());
		return false;
	}
	Serial.printf("Vision paired with %s via %s\n", address.toString().c_str(), path);
	visionAddress.store(uint32_t(address));
	visionStatus.store(VisionStatus::FOUND);
	return true;
}

static bool pairSavedVision(uint32_t deadline)
{
	if (!savedVisionHost.length()) return false;
	Serial.printf("Vision checking saved host %s\n", savedVisionHost.c_str());
	IPAddress address = MDNS.queryHost(savedVisionHost.c_str(), 1000);
	if (address == IPAddress(0, 0, 0, 0))
	{
		Serial.printf("Vision saved host %s did not resolve\n", savedVisionHost.c_str());
		return false;
	}

	return pairVision(address, 80, "/register", deadline);
}

static bool pairVisionService(int index, uint32_t deadline)
{
	IPAddress address = MDNS.address(index);
	const uint16_t port = MDNS.port(index);
	const String hostname = MDNS.hostname(index);
	if (address == IPAddress(0, 0, 0, 0))
	{
		Serial.printf("Vision service %s has no address\n", hostname.c_str());
		return false;
	}
	if (!pairVision(address, port ? port : 80, "/register", deadline)) return false;
	Preferences pairing;
	if (pairing.begin("pairing", false))
	{
		pairing.putString("vision_host", hostname);
		pairing.end();
	}
	savedVisionHost = hostname;
	return true;
}

static bool discoverVisionServices(uint32_t deadline, int &replies)
{
	const int count = MDNS.queryService("luke-vision", "tcp");
	replies += count;
	Serial.printf("Vision mDNS luke-vision: %d, ESP-NOW packets %u pings %u rejected %u\n", count,
		espnowPackets.load(), espnowPings.load(), espnowRejected.load());
	for (int index = 0; index < count && int32_t(deadline - millis()) >= 100; ++index)
		if (pairVisionService(index, deadline)) return true;
	return false;
}

static bool waitForVisionDeadline(uint32_t deadline)
{
	while (int32_t(deadline - millis()) > 0)
	{
		if (visionStatus.load() == VisionStatus::FOUND) return true;
		delay(10);
	}
	return visionStatus.load() == VisionStatus::FOUND;
}

static void connectVision()
{
	const uint32_t deadline = millis() + 30000;
	int replies = 0;
	bool reportedDisconnect = false;
	Serial.printf("Vision search on %s ch %u ip %s, saved host '%s'\n", WiFi.SSID().c_str(),
		WiFi.channel(), WiFi.localIP().toString().c_str(), savedVisionHost.c_str());
	if (pairSavedVision(deadline)) return;
	// ponytail: mDNS queries take up to 3 seconds; reserve that before each query.
	while (int32_t(deadline - millis()) >= 3000)
	{
		if (visionStatus.load() == VisionStatus::FOUND) return;
		if (WiFi.status() != WL_CONNECTED)
		{
			if (!reportedDisconnect) Serial.println("Vision search paused: WiFi disconnected");
			reportedDisconnect = true;
			delay(100);
			continue;
		}
		reportedDisconnect = false;
		if (discoverVisionServices(deadline, replies)) return;
		delay(100);
	}
	if (waitForVisionDeadline(deadline)) return;
	visionStatus.store(VisionStatus::NOT_FOUND);
	Serial.printf("Vision not detected within 30 seconds (%d mDNS replies)\n", replies);
}

void requestVisionSearch()
{
	auto state = visionStatus.load();
	if (state == VisionStatus::SEARCHING || state == VisionStatus::FOUND) return;
	if (!visionStatus.compare_exchange_strong(state, VisionStatus::SEARCHING)) return;
	if (xTaskCreate(
				[](void *)
				{
					connectVision();
					vTaskDelete(nullptr);
				},
				"visionDiscovery", 8192, nullptr, 1, nullptr) != pdPASS)
		visionStatus.store(VisionStatus::TASK_FAILED);
}
static std::atomic<bool> setupOwnsSerial{true};
static void reportSetupConnection(uint32_t now, uint32_t &lastDot, bool &dotted)
{
	if (WiFi.status() == WL_CONNECTED)
	{
		if (dotted) Serial.println();
		dotted = false;
	}
	else if (now - lastDot >= 1000)
	{
		lastDot = now;
		dotted = true;
		Serial.print('.');
	}
}

static void reportSetupAccessPoint(bool &dotted, bool &announced)
{
	const bool active = (WiFi.getMode() & WIFI_AP) != 0;
	if (!active)
	{
		announced = false;
		return;
	}
	if (announced) return;
	announced = true;
	if (dotted) Serial.println();
	dotted = false;
	const IPAddress address = WiFi.softAPIP();
	char ssid[33] = {};
	strncpy(ssid, WiFi.softAPSSID().c_str(), sizeof(ssid) - 1);
	Serial.printf(
		"WiFi setup %u.%u.%u.%u %s\n", address[0], address[1], address[2], address[3], ssid);
}

static void reportSetupEspNow(uint32_t now, uint32_t &lastLog)
{
	if (!espnowReady.load() || espnowPings.load() != 0 ||
		visionStatus.load() == VisionStatus::FOUND || now - lastLog < 10000)
		return;
	lastLog = now;
	if(espnowPackets.load() > 0 || espnowRejected.load() > 0)
	{
		DebugPrint("Vision ESP-NOW idle ch %u, packets %u, rejected %u "
									"(last len %d type %d device %d)\n",
			WiFi.channel(), espnowPackets.load(), espnowRejected.load(), espnowLastLen, espnowLastType,
			espnowLastDevice);
	}
}

static void readSetupSerial(char (&pending)[80], size_t &length)
{
	if (!setupOwnsSerial.load()) return;
	while (Serial.available())
	{
		const char input = Serial.read();
		if (input == '\r') continue;
		if (input != '\n')
		{
			if (length + 1 < sizeof(pending)) pending[length++] = input;
			continue;
		}
		pending[length] = 0;
		for (size_t index = 0; index < length; ++index)
			pending[index] = tolower(static_cast<unsigned char>(pending[index]));
		if (strstr(pending, "restart")) ESP.restart();
		length = 0;
	}
}

static void serialStatusTask(void *)
{
	uint32_t lastDot = 0, lastEspnowLog = 0;
	char pending[80] = {};
	size_t length = 0;
	bool dotted = false, announcedAp = false;
	for (;;)
	{
		const uint32_t now = millis();
		reportSetupConnection(now, lastDot, dotted);
		reportSetupAccessPoint(dotted, announcedAp);
		reportSetupEspNow(now, lastEspnowLog);
		readSetupSerial(pending, length);
		vTaskDelay(pdMS_TO_TICKS(200));
	}
}

void releaseSetupSerial() { setupOwnsSerial.store(false); }

// luke.local is the same for every robot, Luke-XXXXXX.local belongs to one. Called again when the address changes.
static void announceOwnName()
{
	mdns_ip_addr_t address = {};
	address.addr.type = ESP_IPADDR_TYPE_V4;
	address.addr.u_addr.ip4.addr = uint32_t(WiFi.localIP());
	const esp_err_t result = mdns_hostname_exists(mac.c_str()) ? mdns_delegate_hostname_set_address(mac.c_str(), &address)
																															: mdns_delegate_hostname_add(mac.c_str(), &address);
	if (result != ESP_OK) Serial.printf("mDNS: http://%s.local/ will not resolve\n", mac.c_str());
}

static void advertiseRobot()
{
	WiFi.STA.setHostname("luke");
	if (!MDNS.begin("luke"))
		Serial.println("mDNS failed; http://luke.local/ will not resolve");
	else
	{
		MDNS.addService("http", "tcp", 80);
		MDNS.addService("luke-robot", "tcp", 80);
		Serial.println("mDNS ready at http://luke.local/");
		announceOwnName();
		WiFi.onEvent([](arduino_event_id_t) { announceOwnName(); }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
	}
	esp_wifi_set_ps(WIFI_PS_NONE);
	startESPNowProvisioner();
	preferences.begin("pairing", true);
	savedVisionHost =
		preferences.isKey("vision_host") ? preferences.getString("vision_host", "") : "";
	preferences.end();
}

void setupWiFi()
{
	luke.ledStrip(255, 255, 0);
	uint8_t address[6];
	char name[13];
	Network.macAddress(address);
	snprintf(name, sizeof(name), "Luke-%02X%02X%02X", address[3], address[4], address[5]);
	mac = String(name);
	WiFi.setHostname("luke");
	WiFi.mode(WIFI_STA);
	xTaskCreate(serialStatusTask, "serialStatus", 4096, nullptr, 1, nullptr);
	wifiManager.setDebugOutput(false);
	wifiManager.setConnectTimeout(20);
	wifiManager.setMinimumSignalQuality(50);
	wifiManager.setTryConnectDuringConfigPortal(false);
	wifiManager.setAPStaticIPConfig(
		IPAddress(4, 3, 2, 1), IPAddress(4, 3, 2, 1), IPAddress(255, 255, 255, 0));
	if (*WIFI_NAME) WiFi.begin(WIFI_NAME, WIFI_PASSWORD, 0, nullptr, false);
	bool connected = wifiManager.autoConnect(mac.c_str());
	if (!connected) DebugPrint("setup: WiFi autoConnect failed, configuration portal is up\n");
	if (connected) advertiseRobot();
	Serial.println("WiFi IP: " + WiFi.localIP().toString());
}

void setupSerial1() { Serial.begin(115200); }

void setupOTA()
{
	if (!*OTA_PASSWORD) return;
	ArduinoOTA.setHostname("luke");
	// ArduinoOTA would call MDNS.begin again with another name and replace luke.local.
	ArduinoOTA.setMdnsEnabled(false);
	ArduinoOTA.onError([](ota_error_t error) { Serial.printf("ArduinoOTA error: %u\n", error); });
	ArduinoOTA.setPassword(OTA_PASSWORD);
	ArduinoOTA.begin();
	if (WiFi.status() == WL_CONNECTED) MDNS.enableArduino(3232, true);
}

void setupWebServer()
{
	// First, so that its check of the names stands before every address
	webServer.initialize();
	// The camera calls this after it resolves luke.local. Not a user-facing route.
	server.on("/register_vision", HTTP_GET,
		[](AsyncWebServerRequest *request)
		{
			const IPAddress address = request->client()->remoteIP();
			visionAddress.store(uint32_t(address));
			visionStatus.store(VisionStatus::FOUND);
			Serial.printf("Vision registered from %s\n", address.toString().c_str());
			request->send(200, "text/plain", "ok");
		});
}

static bool validVisionPing(const esp_now_recv_info_t *info, const uint8_t *data, int length)
{
	espnowPackets.fetch_add(1);
	if (!info || !data)
	{
		espnowRejected.fetch_add(1);
		return false;
	}
	if (length != int(sizeof(rxMsg)))
	{
		espnowRejected.fetch_add(1);
		espnowLastLen = length;
		espnowLastType = -1;
		espnowLastDevice = -1;
		return false;
	}
	memcpy(&rxMsg, data, sizeof(rxMsg));
	if (rxMsg.msgType != 1 || rxMsg.deviceType != DeviceType::VISION)
	{
		espnowRejected.fetch_add(1);
		espnowLastLen = length;
		espnowLastType = rxMsg.msgType;
		espnowLastDevice = int(rxMsg.deviceType);
		return false;
	}
	espnowPings.fetch_add(1);
	return true;
}

static void sendVisionCredentials(const uint8_t *address)
{
	Serial.printf("Vision ESP-NOW ping from %02X:%02X:%02X:%02X:%02X:%02X\n", address[0], address[1],
		address[2], address[3], address[4], address[5]);
	txMsg.deviceType = DeviceType::ROBOT;
	txMsg.msgType = 2;
	memset(txMsg.ssid, 0, sizeof(txMsg.ssid));
	memset(txMsg.password, 0, sizeof(txMsg.password));
	strncpy(txMsg.ssid, WiFi.SSID().c_str(), sizeof(txMsg.ssid) - 1);
	strncpy(txMsg.password, WiFi.psk().c_str(), sizeof(txMsg.password) - 1);
	esp_now_peer_info_t peer = {};
	memcpy(peer.peer_addr, address, 6);
	peer.channel = WiFi.channel();
	peer.encrypt = false;
	if (!esp_now_is_peer_exist(address) && esp_now_add_peer(&peer) != ESP_OK)
	{
		Serial.println("Vision ESP-NOW peer add failed");
		return;
	}
	const esp_err_t error = esp_now_send(address, (uint8_t *)&txMsg, sizeof(txMsg));
	Serial.printf("Vision ESP-NOW credentials for %s ch %u -> %s\n", txMsg.ssid, peer.channel,
		error == ESP_OK ? "sent" : esp_err_to_name(error));
}

static void onDataRecvProvisioner(const esp_now_recv_info_t *info, const uint8_t *data, int length)
{
	if (validVisionPing(info, data, length)) sendVisionCredentials(info->src_addr);
}

inline void startESPNowProvisioner()
{
	const esp_err_t err = esp_now_init();
	Serial.printf("Vision ESP-NOW init %s, WiFi channel %u, SSID %s\n", esp_err_to_name(err),
		WiFi.channel(), WiFi.SSID().c_str());
	if (err != ESP_OK && err != ESP_ERR_ESPNOW_EXIST) return;
	uint8_t broadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
	if (!esp_now_is_peer_exist(broadcast))
	{
		esp_now_peer_info_t peer = {};
		memcpy(peer.peer_addr, broadcast, 6);
		peer.encrypt = false;
		const esp_err_t peerErr = esp_now_add_peer(&peer);
		if (peerErr != ESP_OK)
			Serial.printf("Vision ESP-NOW broadcast peer %s\n", esp_err_to_name(peerErr));
	}
	esp_now_register_recv_cb(onDataRecvProvisioner);
	espnowReady.store(true);
}
