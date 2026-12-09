/*
 * web_server.cpp - Web server handlers
 * TJ-56-654 Weather Clock
 */

#include "globals.h"
#include <EEPROM.h>
#include <ESP8266mDNS.h>
#include <ArduinoJson.h>
#include "settings.h"
#include "lang_pack.h"

static void sendJSON(JsonDocument& doc);

#include "web_assets.h"

void ICACHE_FLASH_ATTR serveWebUI() {
  server.sendHeader("Cache-Control", "no-cache");
  server.sendHeader("ETag", WEB_ETAG);
  if (server.header("If-None-Match") == WEB_ETAG) { server.send(304); return; }
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.send_P(200, PSTR("text/html; charset=utf-8"),
                reinterpret_cast<const char*>(WEB_PAGE), sizeof(WEB_PAGE));
}

void ICACHE_FLASH_ATTR handleTestNTP() {
  ntpRetry.reset();
  sendNTPRequestAsync();

  server.sendHeader("Location", "/debug");
  server.send(303);
}

void ICACHE_FLASH_ATTR handleTestDisplay() {
  showNumber(8888, false);
  ipDisplayUntil = millis() + 3000UL;

  server.sendHeader("Location", "/debug");
  server.send(303);
}

static bool ICACHE_FLASH_ATTR applySettings(JsonObjectConst values, bool& restart) {
  Config next = config;
  NightSettings nextNight = nightSettings;
  FeatureSettings nextFeatures = featureSettings;
  IqairSettings nextIqair = iqairSettings;
  const char* error = nullptr;
  if (!updateSettings(next, values, error) || !updateNightSettings(nextNight, values, error) ||
      !updateFeatureSettings(nextFeatures, values, error) || !updateIqairSettings(nextIqair, values, error)) {
    server.send(400, "text/plain", error);
    return false;
  }
  restart = strcmp(next.ssid, config.ssid) || strcmp(next.password, config.password) ||
    strcmp(next.hostname, config.hostname) || strcmp(next.ntp_server, config.ntp_server);
  bool weatherChanged = next.latitude != config.latitude || next.longitude != config.longitude ||
    next.weather_enabled != config.weather_enabled || strcmp(nextIqair.api_key, iqairSettings.api_key) != 0;
  if (!saveSettings(next, nextNight, &nextFeatures, &nextIqair)) {
    server.send(500, "text/plain; charset=utf-8", F("Ошибка сохранения"));
    return false;
  }
  config = next;
  nightSettings = nextNight;
  featureSettings = nextFeatures;
  iqairSettings = nextIqair;
  if (!featureSettings.external_enabled) externalCard = ExternalCard();
  applyDisplaySettings();
  if (weatherChanged) resetWeather();
  else refreshSunTimes();
  return true;
}

void ICACHE_FLASH_ATTR handleConfigSave() {
  JsonDocument doc;
  for (int i = 0; i < server.args(); ++i) doc[server.argName(i)] = server.arg(i);
  if (doc.overflowed()) { server.send(413, "text/plain", F("Too large")); return; }
  bool restart;
  if (!applySettings(doc.as<JsonObjectConst>(), restart)) return;
  server.send(200, "text/html; charset=utf-8", restart
    ? F("<meta charset=utf-8><h1>OK</h1>")
    : F("<meta charset=utf-8><meta http-equiv=refresh content='2;url=/'><h1>OK</h1>"));
  if (restart) { delay(1000); ESP.restart(); }
}

void ICACHE_FLASH_ATTR handleAPITime() {
  char timeText[9];
  unsigned long epoch = getAsyncEpoch();
  unsigned long local = timeIsSynced ? epoch + getTotalOffset(epoch) : 0;
  formatClockTime(timeText, sizeof(timeText), true);
  JsonDocument doc;
  doc["time"] = timeText;
  doc["hours"] = unsigned(local / 3600 % 24);
  doc["minutes"] = unsigned(local / 60 % 60);
  doc["seconds"] = unsigned(local % 60);
  doc["epoch"] = epoch;
  doc["synced"] = timeIsSynced;
  sendJSON(doc);
}

void ICACHE_FLASH_ATTR handleAPIStatus() {
  JsonDocument doc;
  JsonObject wifiInfo = doc["wifi"].to<JsonObject>();
  JsonObject timeInfo = doc["time"].to<JsonObject>();
  JsonObject systemInfo = doc["system"].to<JsonObject>();
  JsonObject displayInfo = doc["display"].to<JsonObject>();
  JsonObject unitsInfo = doc["units"].to<JsonObject>();
  JsonObject weatherInfo = doc["weather"].to<JsonObject>();
  JsonObject forecastInfo = doc["forecast"].to<JsonObject>();
  JsonObject cardInfo = doc["card"].to<JsonObject>();

  char timeText[9];
  formatClockTime(timeText, sizeof(timeText), true);
  wifiInfo["ssid"] = WiFi.SSID();
  wifiInfo["ip"] = WiFi.localIP().toString();
  wifiInfo["rssi"] = WiFi.RSSI();
  wifiInfo["hostname"] = config.hostname;
  timeInfo["current"] = timeText;
  timeInfo["timezone_offset"] = config.timezone_offset;
  timeInfo["ntp_synced"] = timeIsSynced;
  unsigned long epoch = getAsyncEpoch();
  timeInfo["epoch"] = epoch;
  timeInfo["offset"] = getTotalOffset(epoch);
  timeInfo["hour_format_24"] = config.hour_format_24;
  timeInfo["dst_enabled"] = config.dst_enabled;
  systemInfo["firmware_version"] = FIRMWARE_VERSION;
  systemInfo["language"] = featureSettings.language; // UI translates after the first status read
  displayInfo["night_active"] = isNightModeActive();
  displayInfo["night_dim"] = bool(featureSettings.night_action);
  displayInfo["screen"] = displayMode;
  displayInfo["paused"] = displayPaused;
  for (uint8_t i = 0; i < DISPLAY_MODE_COUNT; ++i) displayInfo["available"].add(isModeEnabled(i));
  unitsInfo["temperature"] = featureSettings.temperature_unit;
  unitsInfo["wind"] = featureSettings.wind_unit;
  weatherInfo["enabled"] = config.weather_enabled;
  weatherInfo["valid"] = weather.valid;
  weatherInfo["stale"] = weather.stale;
  weatherInfo["temperature"] = weather.temperature;
  weatherInfo["code"] = weather.weathercode;
  weatherInfo["windspeed"] = weather.windspeed;
  weatherInfo["age_seconds"] = weather.valid ? (millis() - weather.lastUpdate) / 1000 : 0;
  weatherInfo["city"] = config.city_name;
  weatherInfo["sunrise"] = sunTimes.sunrise;
  weatherInfo["sunset"] = sunTimes.sunset;
  weatherInfo["source_epoch"] = weather.sourceEpoch;
  weatherInfo["source_age_seconds"] = weather.valid ? weatherSourceAge() : 0;
  weatherInfo["is_day"] = weather.isDay;
  weatherInfo["comfort_valid"] = weather.comfortValid;
  weatherInfo["feels_like"] = weather.feelsLike;
  weatherInfo["humidity"] = weather.humidity;
  weatherInfo["wind_direction"] = weather.windDirection;
  weatherInfo["pressure"] = weather.pressure;
  weatherInfo["aqi"] = weather.aqi;
  weatherInfo["pm25"] = weather.pm25;
  weatherInfo["pm10"] = weather.pm10;
  weatherInfo["aqi_stale"] = weather.aqiStale;
  weatherInfo["aqi_us"] = weather.aqiIsUS;
  for (uint8_t i = 0; i < forecast.count; ++i) {
    JsonObject hour = forecastInfo["hours"].add<JsonObject>();
    hour["epoch"] = forecast.hours[i].epoch;
    hour["temperature"] = forecast.hours[i].temperature;
    hour["rain"] = forecast.hours[i].rain;
  }
  for (const auto& item : forecast.days) {
    JsonObject day = forecastInfo["days"].add<JsonObject>();
    day["epoch"] = item.epoch; day["valid"] = item.valid;
    day["low"] = item.low; day["high"] = item.high; day["uv"] = item.uv;
    day["pressure"] = item.pressure; day["pressure_min"] = item.pressureMin; day["pressure_max"] = item.pressureMax;
  }
  cardInfo["enabled"] = bool(featureSettings.external_enabled);
  cardInfo["active"] = externalCardActive();
  if (externalCardActive()) {
    cardInfo["title"] = externalCard.title; cardInfo["value"] = externalCard.value;
    cardInfo["unit"] = externalCard.unit;
    cardInfo["remaining_seconds"] = (externalCard.ttl - uint32_t(millis() - externalCard.received)) / 1000;
  }
  systemInfo["uptime"] = millis() / 1000;
  systemInfo["free_heap"] = ESP.getFreeHeap();
  systemInfo["max_free_block"] = ESP.getMaxFreeBlockSize();
  systemInfo["heap_fragmentation"] = ESP.getHeapFragmentation();
  systemInfo["chip_id"] = String(ESP.getChipId(), HEX);
  sendJSON(doc);
}

void ICACHE_FLASH_ATTR handleAPIDebug() {
  JsonDocument doc;
  doc["internet_connected"] = internetConnected;
  doc["ntp_attempts"] = ntpAttempts;
  doc["ntp_successes"] = ntpSuccesses;
  doc["last_error"] = lastError;
  doc["gateway"] = WiFi.gatewayIP().toString();
  doc["dns"] = WiFi.dnsIP().toString();
  sendJSON(doc);
}

void ICACHE_FLASH_ATTR handleAPIWeather() {
  JsonDocument doc;
  doc["enabled"] = config.weather_enabled;
  doc["valid"] = weather.valid;
  doc["temperature"] = weather.temperature;
  doc["weathercode"] = weather.weathercode;
  doc["windspeed"] = weather.windspeed;
  doc["last_update"] = weather.lastUpdate;
  doc["stale"] = weather.stale;
  doc["age_seconds"] = weather.valid ? (millis() - weather.lastUpdate) / 1000 : 0;
  doc["pressure"] = weather.pressure;
  doc["sunrise"] = sunTimes.sunrise;
  doc["sunset"] = sunTimes.sunset;
  doc["sunrise_minutes"] = sunTimes.sunriseMinutes;
  doc["sunset_minutes"] = sunTimes.sunsetMinutes;
  sendJSON(doc);
}

// Buffered writer keeps JSON escaped correctly without assembling another large String.
class ResponseWriter {
  char buffer[128];
  size_t used = 0;
public:
  size_t write(uint8_t byte) {
    buffer[used++] = char(byte);
    if (used == sizeof(buffer)) flush();
    return 1;
  }
  size_t write(const uint8_t* data, size_t size) {
    for (size_t i = 0; i < size; ++i) write(data[i]);
    return size;
  }
  void flush() {
    if (used) server.sendContent(buffer, used);
    used = 0;
  }
};

static void ICACHE_FLASH_ATTR sendJSON(JsonDocument& doc) {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json", F(""));
  ResponseWriter writer;
  serializeJson(doc, writer);
  writer.flush();
  server.sendContent("");
}

void ICACHE_FLASH_ATTR handleAPIConfigExport() {
  JsonDocument doc;
  exportSettings(config, doc);
  exportNightSettings(nightSettings, doc);
  exportFeatureSettings(featureSettings, doc);
  exportIqairSettings(iqairSettings, doc);
  server.sendHeader("Content-Disposition", "attachment; filename=clock-config.json");
  sendJSON(doc);
}

static bool ICACHE_FLASH_ATTR readObject(JsonDocument& doc, size_t limit) {
  const String body = server.arg("plain");
  // Match the other JSON entry points: one reader type avoids another parser
  // instantiation in flash. ArduinoJson 7 copies strings into the document.
  if (!server.hasArg("plain") || body.length() > limit ||
      deserializeJson(doc, body.c_str(), DeserializationOption::NestingLimit(2)) || !doc.is<JsonObject>()) {
    server.send(400, "text/plain", F("Bad JSON")); return false;
  }
  return true;
}

static void ICACHE_FLASH_ATTR handleDisplayControl() {
  JsonDocument doc;
  if (!readObject(doc, 128)) return;
  const char* action = doc["action"].as<const char*>();
  int screen = doc["screen"].is<int>() ? doc["screen"].as<int>() : -1;
  if (!action || !controlDisplay(action, screen)) {
    server.send(400, "text/plain", F("Invalid screen action")); return;
  }
  server.send(200, "application/json", F("{\"status\":\"ok\"}"));
}

static void ICACHE_FLASH_ATTR handleExternalCard() {
  if (!featureSettings.external_enabled) { server.send(403, "text/plain", F("External cards disabled")); return; }
  JsonDocument doc;
  if (!readObject(doc, 512)) return;
  static bool accepted = false;
  static uint32_t lastAccepted = 0;
  if (accepted && uint32_t(millis() - lastAccepted) < 1000) {
    server.send(429, "text/plain", F("Too fast")); return;
  }
  const char* error = nullptr;
  if (!updateExternalCard(externalCard, doc.as<JsonObjectConst>(), millis(), error)) {
    server.send(400, "text/plain", error); return;
  }
  accepted = true; lastAccepted = millis(); invalidateDisplay();
  server.send(200, "application/json", F("{\"status\":\"ok\"}"));
}

void ICACHE_FLASH_ATTR handleAPIConfigImport() {
  JsonDocument doc;
  if (!readObject(doc, 2048)) return;
  bool restart;
  if (!applySettings(doc.as<JsonObjectConst>(), restart)) return;
  server.send(200, "application/json", restart
    ? "{\"status\":\"ok\",\"restart\":true}"
    : "{\"status\":\"ok\",\"restart\":false}");
  if (restart) { delay(1000); ESP.restart(); }
}

void ICACHE_FLASH_ATTR handleEEPROMClear() {
  if (!requireMaintenanceAuth()) return;
  EEPROM.begin(512);
  for (int i = 0; i < 512; i++) {
    EEPROM.write(i, 0xFF);
  }
  EEPROM.commit();
  EEPROM.end();

  server.send(200, "application/json", F("{\"status\":\"ok\"}"));

  delay(1000);
  WiFi.persistent(true);
  WiFi.disconnect(true);
  WiFi.persistent(false);
  ESP.restart();
}

void ICACHE_FLASH_ATTR handleReboot() {
  if (!requireMaintenanceAuth()) return;

  server.send(200, "application/json", F("{\"status\":\"ok\"}"));

  delay(1000);
  ESP.restart();
}

void ICACHE_FLASH_ATTR handleI2CScan() {
  JsonDocument doc;
  JsonObject scan = doc["i2c_scan"].to<JsonObject>();
  JsonArray devices = scan["devices"].to<JsonArray>();
  int deviceCount = 0;
  char addr[5];

  for (uint8_t address = 0x08; address <= 0x77; address++) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      snprintf(addr, sizeof(addr), "0x%02x", address);
      JsonObject dev = devices.add<JsonObject>();
      dev["address"] = addr;
      dev["decimal"] = address;
      deviceCount++;
    }
    delay(1);
  }
  scan["count"] = deviceCount;
  JsonObject test = scan["oled_test"].to<JsonObject>();
  Wire.beginTransmission(0x3C);
  test["0x3C"] = Wire.endTransmission() == 0 ? "FOUND" : "no";
  Wire.beginTransmission(0x3D);
  test["0x3D"] = Wire.endTransmission() == 0 ? "FOUND" : "no";
  sendJSON(doc);
}

// Setup web server
void ICACHE_FLASH_ATTR setupWebServer() {
  setupWebUpdate();
  setupLanguageRoutes();

  server.on("/", HTTP_GET, serveWebUI);
  server.on("/config", HTTP_GET, serveWebUI);
  server.on("/config", HTTP_POST, handleConfigSave);
  server.on("/maintenance/pin", HTTP_POST, handleShowMaintenancePIN);
  server.on("/api/maintenance/verify", HTTP_POST, []() {
    if (requireMaintenanceAuth()) server.send(200, "application/json", F("{\"status\":\"ok\"}"));
  });
  server.on("/debug", HTTP_GET, serveWebUI);
  server.on("/test-ntp", HTTP_GET, handleTestNTP);
  server.on("/test-display", HTTP_GET, handleTestDisplay);
  server.on("/api/time", HTTP_GET, handleAPITime);
  server.on("/api/status", HTTP_GET, handleAPIStatus);
  server.on("/api/display", HTTP_POST, handleDisplayControl);
  server.on("/api/card", HTTP_POST, handleExternalCard);
  server.on("/api/debug", HTTP_GET, handleAPIDebug);
  server.on("/api/weather", HTTP_GET, handleAPIWeather);
  server.on("/api/config", HTTP_GET, handleAPIConfigExport);
  server.on("/api/config", HTTP_POST, handleAPIConfigImport);
  server.on("/api/eeprom-clear", HTTP_POST, handleEEPROMClear);
  server.on("/api/reboot", HTTP_POST, handleReboot);
  server.on("/api/i2c-scan", HTTP_GET, handleI2CScan);

  server.begin();

  if (MDNS.begin(config.hostname)) {
    MDNS.addService("http", "tcp", 80);
  }
}
