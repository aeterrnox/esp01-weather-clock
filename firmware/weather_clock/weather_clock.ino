/*
 * TJ-56-654 Weather Clock - Custom NTP Firmware with OTA
 *
 * Hardware:
 * - ESP-01S (ESP8266)
 * - GM009605v4.3 OLED 128x64 display (SSD1306 I2C)
 *
 * Connections:
 * - GPIO0 -> OLED SDA (I2C Data) - SWAPPED!
 * - GPIO2 -> OLED SCL (I2C Clock) - SWAPPED!
 *
 * Features:
 * - Async NTP time sync
 * - Async weather from Open-Meteo API
 * - OTA updates (web + ArduinoOTA)
 * - WiFi resilience with exponential backoff
 * - "Thanos snap" dissolve transition effect
 */

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <WiFiUdp.h>
#include <EEPROM.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <WiFiManager.h>

#include "config.h"
#include "globals.h"
#include "settings.h"
#include "lang_pack.h"

// ============ Global variable definitions ============

// Configuration
Config config;

// OLED Display
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// NTP Client
WiFiUDP ntpUDP;

// Web server
ESP8266WebServer server(80);

// State machines — volatile: written from ESPAsyncTCP callbacks, read in main loop
volatile WeatherState weatherState = WEATHER_IDLE;
volatile NTPState ntpState = NTP_IDLE;
WiFiConnectionState wifiConnState = WIFI_CONN_IDLE;

// Retry configurations
RetryConfig ntpRetry;
RetryConfig weatherRetry;
WiFiRetryConfig wifiRetry;

// NTP packet buffer and timing
byte ntpPacketBuffer[48];
unsigned long ntpRequestTime = 0;

// Independent epoch tracking
unsigned long syncedEpoch = 0;
unsigned long syncedMillis = 0;
bool timeIsSynced = false;

// WiFi connection timing
unsigned long wifiConnectStart = 0;

// Display state
bool colonBlink = false;
unsigned long lastBlinkTime = 0;
unsigned long lastNTPUpdate = 0;
unsigned long ipDisplayUntil = 0;

// Debug variables
String lastError = "";
int ntpAttempts = 0;
int ntpSuccesses = 0;
bool internetConnected = false;

// Weather and sun data
WeatherData weather;
SunTimes sunTimes;
FeatureSettings featureSettings;
IqairSettings iqairSettings;
ForecastData forecast;
ExternalCard externalCard;
bool displayPaused = false;

// Display rotation state
uint8_t displayMode = 0;
unsigned long lastModeSwitch = 0;
unsigned long lastWeatherUpdate = 0;
unsigned long weatherRequestStart = 0;  // Tracks when WEATHER_REQUESTING began (TCP hang watchdog)

// Dissolve transition state
bool inTransition = false;
unsigned long transitionStart = 0;
unsigned long lastDissolveFrame = 0;
uint8_t nextDisplayMode = 0;

// ============ Helper functions ============

void ICACHE_FLASH_ATTR safeStringCopy(const String& src, char* dest, size_t maxLen) {
  src.toCharArray(dest, maxLen);
  dest[maxLen - 1] = '\0';
}

// ============ Triple power-cycle factory reset ============
//
// How it works: on each boot we increment a counter in EEPROM.
// If the device runs for >10s the counter is cleared back to 0.
// 3 quick power cycles before the 10s window = factory reset:
//   clears WiFi credentials, reboots into WiFiManager AP mode.

void ICACHE_FLASH_ATTR checkFactoryReset() {
  EEPROM.begin(512);
  ResetCounter rc;
  EEPROM.get(RESET_COUNTER_ADDR, rc);

  if (rc.magic != RESET_COUNTER_MAGIC) {
    rc.magic = RESET_COUNTER_MAGIC;
    rc.count = 0;
  }

  rc.count++;

  if (rc.count >= RESET_COUNTER_TRIPS) {

    // Atomicity: clear credentials FIRST (saveConfig commits), then zero counter.
    // If power fails between the two commits, the device boots into AP mode next
    // time (creds are already cleared) — instead of being in a "counter zeroed but
    // creds still valid" inconsistent state.
    memset(config.ssid, 0, sizeof(config.ssid));
    memset(config.password, 0, sizeof(config.password));
    EEPROM.end();          // close current handle before saveConfig opens its own
    saveConfig();          // commits cleared credentials to flash
    WiFi.persistent(true);
    WiFi.disconnect(true);
    WiFi.persistent(false);

    EEPROM.begin(512);
    rc.count = 0;
    EEPROM.put(RESET_COUNTER_ADDR, rc);
    EEPROM.commit();
    EEPROM.end();

    // Show reset screen
    showSetupScreen(true);

    delay(4000);
    ESP.restart();
    return;
  }

  EEPROM.put(RESET_COUNTER_ADDR, rc);
  EEPROM.commit();
  EEPROM.end();
}

// ============ EEPROM functions ============

void ICACHE_FLASH_ATTR loadConfig() {
  EEPROM.begin(512);

  Config tempConfig;
  EEPROM.get(0, tempConfig);

  if (tempConfig.magic == CONFIG_MAGIC) {
    config = tempConfig;
  } else {
    config.magic = CONFIG_MAGIC;
    saveConfig();
  }

  EEPROM.end();
}

void ICACHE_FLASH_ATTR saveConfig() {
  EEPROM.begin(512);
  EEPROM.put(0, config);
  EEPROM.commit();
  EEPROM.end();
}

// Web OTA (/update) handles firmware updates; ArduinoOTA is omitted to keep 1MB flash headroom.
void ICACHE_FLASH_ATTR setupOTA() {}

// ============ Setup ============

void setup() {
  delay(100);

  randomSeed(ESP.getChipId() ^ micros());

  Wire.begin(I2C_SDA, I2C_SCL);

  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {
    display.begin(SSD1306_SWITCHCAPVCC, 0x3D);
  }

  // Apply persisted orientation/brightness before the first rendered frame.
  loadConfig();
  loadNightSettings();
  loadFeatureSettings();
  loadIqairSettings();
  loadLanguagePack();
  applyDisplaySettings();
  showStartupAnimation();

  // Check for triple power-cycle factory reset (must be after display+config init)
  checkFactoryReset();

  // Setup WiFi
  setupWiFi();

  // Maintenance code is independent of WiFi credentials and never exported.
  setupMaintenance();

  // Setup OTA
  setupOTA();

  // Setup web server
  setupWebServer();

  // Setup NTP
  ntpUDP.begin(2390);

  // Initialize timing to prevent immediate flicker/transition
  lastBlinkTime = millis();
  lastModeSwitch = millis();
  colonBlink = true;

  // Start normal display immediately; the PIN is shown only on user request.
  ipDisplayUntil = 0;
  invalidateDisplay();
}

// ============ Loop ============

void loop() {
  // Handle web server
  server.handleClient();
  MDNS.update();

  // WiFi reconnection logic
  static unsigned long lastWiFiCheck = 0;
  if (millis() - lastWiFiCheck > 1000) {
    lastWiFiCheck = millis();

    if (WiFi.status() != WL_CONNECTED && wifiConnState == WIFI_CONN_CONNECTED) {
      wifiConnState = WIFI_CONN_FAILED;
      internetConnected = false;
      invalidateDisplay();
      wifiRetry.reset();
      wifiRetry.scheduleRetry();
    }

    if (wifiConnState == WIFI_CONN_FAILED && wifiRetry.isRetryTime()) {
      if (wifiRetry.currentRetry >= 5 && WiFi.getMode() != WIFI_AP_STA) {
        // Must set mode BEFORE WiFi.begin() — begin() resets mode to STA killing the AP
        WiFi.mode(WIFI_AP_STA);
        WiFi.softAP("TJ56654-Setup", "12345678");
      }

      // Reconnect STA side without changing mode (preserves AP_STA if active)
      if (WiFi.getMode() == WIFI_AP_STA) {
        // Use low-level reconnect to keep AP alive
        WiFi.disconnect(false);
        if (strlen(config.password) > 0) {
          WiFi.begin(config.ssid, config.password);
        } else {
          WiFi.begin(config.ssid);
        }
        WiFi.mode(WIFI_AP_STA);  // Restore AP_STA after begin() may have reset it
      } else {
        if (strlen(config.password) > 0) {
          WiFi.begin(config.ssid, config.password);
        } else {
          WiFi.begin(config.ssid);
        }
      }
      wifiConnState = WIFI_CONN_CONNECTING;
      wifiConnectStart = millis();
    }
  }

  // Process async WiFi reconnection
  processWiFiConnection();

  // Independent non-blocking network state machines.
  processNTPResponse();
  processWeather();

  // Clear factory-reset boot counter after 10s of normal operation
  static bool resetCounterCleared = false;
  if (!resetCounterCleared && millis() > RESET_COUNTER_WINDOW) {
    EEPROM.begin(512);
    ResetCounter rc = { RESET_COUNTER_MAGIC, 0 };
    EEPROM.put(RESET_COUNTER_ADDR, rc);
    EEPROM.commit();
    EEPROM.end();
    resetCounterCleared = true;
  }

  // Blink colon every second
  if (millis() - lastBlinkTime > 500) {
    colonBlink = !colonBlink;
    lastBlinkTime = millis();
  }
  updateDisplayRotation();
}
