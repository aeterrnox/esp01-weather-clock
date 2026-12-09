/* Weather acquisition and retry scheduling. */
#include <ESPAsyncTCP.h>
#define ASYNCHTTPREQUEST_GENERIC_VERSION_MIN_TARGET "AsyncHTTPRequest_Generic v1.13.0"
#define ASYNCHTTPREQUEST_GENERIC_VERSION_MIN 1013000
#include <AsyncHTTPRequest_Generic.h>
#include "globals.h"
#include <ArduinoJson.h>
#include <math.h>
#include "bounded_json.h"

static AsyncHTTPRequest weatherRequest;
static AsyncHTTPRequest aqiRequest;
static bool weatherStarted = false;
static bool fetchingAQI = false, aqiPending = false;
static constexpr size_t WEATHER_RESPONSE_LIMIT = 3072;

static void ICACHE_FLASH_ATTR weatherFailed(const String& message) {
  if (fetchingAQI) {
    weather.aqiStale = true;
    fetchingAQI = false;
    weatherState = WEATHER_IDLE;
    return;
  }
  // Keep the last good reading visible, but explicitly mark it stale.
  lastError = message;
  weather.stale = true;
  weatherState = WEATHER_IDLE;
  if (!weatherRetry.scheduleRetry(millis())) {
    weatherRetry.reset();
    lastWeatherUpdate = millis();  // exhausted burst: wait a full normal interval
  }
  invalidateDisplay();
}

static float ICACHE_FLASH_ATTR usAqiToPm25(int aqi) {
  static const uint16_t bp[7][2] = {
    {0, 0}, {50, 90}, {100, 354}, {150, 554}, {200, 1254}, {300, 2254}, {500, 3254}
  };
  for (uint8_t i = 0; i < 6; ++i) {
    if (aqi <= bp[i + 1][0]) {
      float clo = bp[i][1] * 0.1f;
      return clo + (aqi - bp[i][0]) * (bp[i + 1][1] * 0.1f - clo) / (bp[i + 1][0] - bp[i][0]);
    }
  }
  return 325.4f;
}

static bool ICACHE_FLASH_ATTR readFloat(JsonVariantConst value, float low, float high, float& out) {
  if (!value.is<float>() || value.is<bool>()) return false;
  const float number = value.as<float>();
  if (!isfinite(number) || number < low || number > high) return false;
  out = number;
  return true;
}

static int ICACHE_FLASH_ATTR readInt(JsonVariantConst value, float low, float high, int fallback) {
  float number;
  return readFloat(value, low, high, number) ? int(number) : fallback;
}

static uint32_t ICACHE_FLASH_ATTR readEpoch(JsonVariantConst value) {
  return value.is<uint32_t>() && value.as<uint32_t>() >= 1577836800UL &&
    value.as<uint32_t>() < 4102444800UL ? value.as<uint32_t>() : 0;
}

uint32_t ICACHE_FLASH_ATTR weatherSourceAge() {
  uint32_t elapsed = uint32_t(millis() - weather.lastUpdate) / 1000;
  uint32_t now = getAsyncEpoch();
  if (timeIsSynced && weather.sourceEpoch && now > weather.sourceEpoch && now - weather.sourceEpoch > elapsed)
    return now - weather.sourceEpoch;
  return elapsed;
}

void ICACHE_FLASH_ATTR refreshSunTimes() {
  SunTimes next;
  uint32_t now = getAsyncEpoch();
  uint32_t day = (now + getTotalOffset(now)) / 86400;
  for (const auto& item : forecast.days) {
    if (!item.epoch || !item.sunrise || !item.sunset) continue;
    const uint32_t localSunrise = item.sunrise + getTotalOffset(item.sunrise);
    if (timeIsSynced && localSunrise / 86400 != day) continue;
    next.sunriseMinutes = localSunrise / 60 % 1440;
    next.sunsetMinutes = (item.sunset + getTotalOffset(item.sunset)) / 60 % 1440;
    next.lastDay = int(localSunrise / 86400);
    break;
  }
  // This runs every loop. Format only changed values, including date/offset
  // changes; missing or expired events retain the default "--:--" labels.
  if (next.lastDay != sunTimes.lastDay || next.sunriseMinutes != sunTimes.sunriseMinutes ||
      next.sunsetMinutes != sunTimes.sunsetMinutes) {
    if (next.lastDay >= 0) {
      snprintf(next.sunrise, sizeof(next.sunrise), "%02u:%02u", unsigned(next.sunriseMinutes / 60),
               unsigned(next.sunriseMinutes % 60));
      snprintf(next.sunset, sizeof(next.sunset), "%02u:%02u", unsigned(next.sunsetMinutes / 60),
               unsigned(next.sunsetMinutes % 60));
    }
    sunTimes = next;
    invalidateDisplay();
  }
}

static bool ICACHE_FLASH_ATTR responseWithinBudget(AsyncHTTPRequest* request) {
  if (request->responseLength() <= WEATHER_RESPONSE_LIMIT &&
      request->available() <= WEATHER_RESPONSE_LIMIT)
    return true;
  weatherState = WEATHER_IDLE; // suppress synchronous abort callbacks
  request->abort();
  weatherFailed(F("Weather >3KB"));
  return false;
}

void ICACHE_FLASH_ATTR onWeatherResponse(void*, AsyncHTTPRequest* request, int readyState) {
  if (weatherState != WEATHER_REQUESTING || request != (fetchingAQI ? &aqiRequest : &weatherRequest) ||
      !responseWithinBudget(request) || readyState != 4) return;
  int code = request->responseHTTPcode();
  if (code != 200) {
    weatherFailed(String("Weather API: ") + code);
    return;
  }

  BoundedJsonAllocator allocator;
  JsonDocument doc(&allocator);
  String payload = request->responseText();
  if (payload.length() > WEATHER_RESPONSE_LIMIT ||
      deserializeJson(doc, payload.c_str(), DeserializationOption::NestingLimit(5))) {
    weatherFailed(F("Weather JSON"));
    return;
  }
  JsonObject current = doc["current"];
  if (fetchingAQI) {
    fetchingAQI = false;
    weatherState = WEATHER_IDLE;
    bool useIQ = iqairSettings.api_key[0] != '\0';
    JsonObject poll = doc["data"]["current"]["pollution"];
    int aqi = useIQ ? readInt(poll["aqius"], 0, 500, -1) : readInt(current["european_aqi"], 0, 500, -1);
    if (aqi >= 0) {
      weather.aqi = aqi;
      weather.aqiIsUS = useIQ;
      weather.pm25 = -1.0f;
      weather.pm10 = -1.0f;
      if (useIQ) {
        if (!strcmp(poll["mainus"] | "", "p2")) weather.pm25 = usAqiToPm25(aqi);
      } else {
        readFloat(current["pm2_5"], 0, 2000, weather.pm25);
        readFloat(current["pm10"], 0, 2000, weather.pm10);
      }
      weather.aqiStale = false;
      invalidateDisplay();
    } else {
      weather.aqiStale = true;
    }
    return;
  }
  float temperature, windspeed;
  if (!readFloat(current["temperature_2m"], -100, 70, temperature) ||
      !readFloat(current["wind_speed_10m"], 0, 500, windspeed) ||
      !current["weather_code"].is<int>() || !readEpoch(current["time"])) {
    weatherFailed(F("Weather fields"));
    return;
  }
  int codeValue = current["weather_code"];
  if (codeValue < 0 || codeValue > 99) {
    weatherFailed(F("Weather values"));
    return;
  }

  weather.temperature = temperature;
  weather.windspeed = windspeed;
  weather.weathercode = codeValue;
  weather.sourceEpoch = readEpoch(current["time"]);
  weather.feelsLike = 0;
  weather.comfortValid = readFloat(current["apparent_temperature"], -120, 100, weather.feelsLike);
  weather.humidity = readInt(current["relative_humidity_2m"], 0, 100, -1);
  weather.windDirection = readInt(current["wind_direction_10m"], 0, 360, -1);
  weather.pressure = -1.0f; readFloat(current["surface_pressure"], 500, 1150, weather.pressure);
  weather.isDay = current["is_day"].is<int>() ? current["is_day"].as<int>() != 0 : true;
  weather.lastUpdate = millis();
  weather.valid = true;
  weather.stale = false;

  ForecastData next;
  JsonObject hourly = doc["hourly"];
  for (uint8_t i = 0; i < 6; ++i) {
    uint32_t epoch = readEpoch(hourly["time"][i]);
    float t;
    if (!epoch || !readFloat(hourly["temperature_2m"][i], -100, 70, t) ||
        (next.count && epoch <= next.hours[next.count - 1].epoch)) continue;
    auto& hour = next.hours[next.count++];
    hour.epoch = epoch;
    hour.temperature = t;
    hour.rain = readInt(hourly["precipitation_probability"][i], 0, 100, -1);
  }
  JsonObject daily = doc["daily"];
  for (uint8_t i = 0; i < 3; ++i) {
    auto& day = next.days[i];
    day.epoch = readEpoch(daily["time"][i]);
    day.sunrise = readEpoch(daily["sunrise"][i]); day.sunset = readEpoch(daily["sunset"][i]);
    day.valid = day.epoch &&
      readFloat(daily["temperature_2m_min"][i], -100, 70, day.low) &&
      readFloat(daily["temperature_2m_max"][i], -100, 70, day.high) &&
      day.low <= day.high;
    readFloat(daily["uv_index_max"][i], 0, 30, day.uv);
    readFloat(daily["surface_pressure_mean"][i], 500, 1150, day.pressure);
    readFloat(daily["surface_pressure_min"][i], 500, 1150, day.pressureMin);
    readFloat(daily["surface_pressure_max"][i], 500, 1150, day.pressureMax);
  }
  forecast = next;
  refreshSunTimes();
  weatherRetry.reset();
  weatherState = WEATHER_IDLE;
  aqiPending = true;
  lastError = "";
  invalidateDisplay();
}

static void ICACHE_FLASH_ATTR startWeatherRequest(const char* url, bool isAQI) {
  AsyncHTTPRequest& req = isAQI ? aqiRequest : weatherRequest;
  fetchingAQI = isAQI;
  weatherRequestStart = millis();
  weatherState = WEATHER_REQUESTING;
  req.onReadyStateChange(onWeatherResponse);
  req.onData([](void*, AsyncHTTPRequest* request, size_t) {
    if (weatherState == WEATHER_REQUESTING && request == (fetchingAQI ? &aqiRequest : &weatherRequest))
      responseWithinBudget(request);
  });
  req.setTimeout(10);
  if (!req.open("GET", url) || !req.send()) {
    if (weatherState == WEATHER_REQUESTING) weatherFailed(F("Weather req"));
  }
}

static void ICACHE_FLASH_ATTR fetchAQIAsync() {
  if (!config.weather_enabled || WiFi.status() != WL_CONNECTED || weatherState != WEATHER_IDLE) return;
  char url[192];
  int length = iqairSettings.api_key[0]
    ? snprintf_P(url, sizeof(url),
        PSTR("http://api.airvisual.com/v2/nearest_city?lat=%.6f&lon=%.6f&key=%s"),
        config.latitude, config.longitude, iqairSettings.api_key)
    : snprintf_P(url, sizeof(url),
        PSTR("http://air-quality-api.open-meteo.com/v1/air-quality?latitude=%.6f&longitude=%.6f"
             "&current=european_aqi,pm2_5,pm10&timeformat=unixtime"),
        config.latitude, config.longitude);
  aqiPending = false;
  if (length > 0 && size_t(length) < sizeof(url)) startWeatherRequest(url, true);
}

void ICACHE_FLASH_ATTR fetchWeatherAsync() {
  if (!config.weather_enabled || WiFi.status() != WL_CONNECTED || weatherState != WEATHER_IDLE)
    return;

  char url[512];
  int length =
      snprintf_P(url, sizeof(url),
                 PSTR("http://api.open-meteo.com/v1/forecast?latitude=%.6f&longitude=%.6f"
                      "&current=temperature_2m,apparent_temperature,relative_humidity_2m,"
                      "weather_code,wind_speed_10m,wind_direction_10m,is_day,surface_pressure"
                      "&hourly=temperature_2m,precipitation_probability&daily=temperature_2m_min,"
                      "temperature_2m_max,sunrise,sunset,uv_index_max,surface_pressure_min,"
                      "surface_pressure_mean,surface_pressure_max"
                      "&timezone=auto&timeformat=unixtime&past_days=1&forecast_days=2"
                      "&past_hours=0&forecast_hours=6"),
                 config.latitude, config.longitude);
  if (length < 0 || size_t(length) >= sizeof(url)) { weatherFailed(F("Weather URL")); return; }

  weatherStarted = true;
  aqiPending = false;
  lastWeatherUpdate = millis();
  weatherRetry.consume();
  startWeatherRequest(url, false);
}

void ICACHE_FLASH_ATTR resetWeather() {
  // Suppress the abort callback before releasing the transport.
  weatherState = WEATHER_IDLE;
  weatherRequest.abort();
  aqiRequest.abort();
  weatherRetry.reset();
  weatherStarted = false;
  fetchingAQI = false;
  aqiPending = false;
  weather = WeatherData();
  forecast = ForecastData();
  sunTimes = SunTimes();
  invalidateDisplay();
}

void ICACHE_FLASH_ATTR processWeather() {
  refreshSunTimes();
  if (weather.valid && !weather.stale &&
      (uint32_t(millis() - weather.lastUpdate) >= config.weather_interval * 1000UL ||
       weatherSourceAge() > 7200 || (timeIsSynced && weather.sourceEpoch > getAsyncEpoch() + 3600))) {
    weather.stale = true;
    invalidateDisplay();
  }
  if (weatherState == WEATHER_REQUESTING && uint32_t(millis() - weatherRequestStart) > 15000UL) {
    weatherState = WEATHER_IDLE;
    (fetchingAQI ? aqiRequest : weatherRequest).abort();
    weatherFailed(F("Weather: request timeout"));
  }
  static bool bootReady = false;
  if (millis() > 10000UL) bootReady = true;
  if (!bootReady || !config.weather_enabled || WiFi.status() != WL_CONNECTED ||
      weatherState != WEATHER_IDLE) return;

  if (weatherRetry.pending) {
    if (weatherRetry.isRetryTime(millis())) fetchWeatherAsync();
  } else if (aqiPending) {
    fetchAQIAsync();
  } else if (!weatherStarted || uint32_t(millis() - lastWeatherUpdate) >=
                                    (weather.valid ? config.weather_interval : 60UL) * 1000UL) {
    // No reading yet (boot, new location): try again in a minute, not after a full interval.
    fetchWeatherAsync();
  }
}
