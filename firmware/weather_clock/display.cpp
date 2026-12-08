/*
 * display.cpp - Display functions for OLED
 * TJ-56-654 Weather Clock
 */

#include "globals.h"
#include "lang_pack.h"
#include "weather_icons.h"
#include "status_icons.h"
#include "display_text.h"

static bool displayDirty = true;
static bool displaySleeping = false;
static int appliedBrightness = -1;

static float ICACHE_FLASH_ATTR displayTemperature(float value) {
  return featureSettings.temperature_unit ? value * 1.8f + 32 : value;
}

static const char* ICACHE_FLASH_ATTR temperatureUnit() { return featureSettings.temperature_unit ? "°F" : "°C"; }

static const uint8_t* ICACHE_FLASH_ATTR currentWeatherIcon() {
  return !weather.isDay && weather.weathercode <= 2 && weather.weathercode >= 0 ? weather_moon : weatherIcon(weather.weathercode);
}

static void ICACHE_FLASH_ATTR applyBrightness(int level) {
  level = level < 0 ? 0 : level > 7 ? 7 : level;
  if (appliedBrightness == level) return;
  display.ssd1306_command(SSD1306_SETCONTRAST);
  display.ssd1306_command(32 + level * (255 - 32) / 7);
  appliedBrightness = level;
}

bool ICACHE_FLASH_ATTR externalCardActive() {
  return featureSettings.external_enabled && externalCard.ttl && uint32_t(millis() - externalCard.received) < externalCard.ttl;
}

// A missing/expired today entry must never be replaced with tomorrow's UV.
static float ICACHE_FLASH_ATTR forecastUV(uint8_t ahead) {
  if (!config.weather_enabled || !weather.valid || !timeIsSynced) return -1;
  uint32_t now = getAsyncEpoch();
  uint32_t target = (now + getTotalOffset(now)) / 86400 + ahead;
  for (const auto& day : forecast.days)
    if (day.epoch && (day.epoch + getTotalOffset(day.epoch)) / 86400 == target) return day.uv;
  return -1;
}

void ICACHE_FLASH_ATTR drawDisplayText(const char* text, int top, int height, uint8_t maxSize) {
  displayText(text, top, height, maxSize);
}

static const char* ICACHE_FLASH_ATTR uvLevel(int index) {
  return oledStr(index < 3 ? OS_UV_LOW : index < 6 ? OS_UV_MOD : index < 8 ? OS_UV_HIGH : index < 11 ? OS_UV_VHIGH : OS_UV_EXT);
}

static const char* ICACHE_FLASH_ATTR aqiLevel(int aqi) {
  return oledStr(aqi < 20 ? OS_AQI_GOOD : aqi < 40 ? OS_AQI_FAIR : aqi < 60 ? OS_AQI_MOD : aqi < 80 ? OS_AQI_POOR : aqi < 100 ? OS_AQI_VPOOR : OS_AQI_HAZ);
}

static const char* ICACHE_FLASH_ATTR moonPhaseName(int phase1000) {
  if (phase1000 < 30 || phase1000 >= 970) return oledStr(OS_MOON_NEW);
  if (phase1000 < 220) return oledStr(OS_MOON_WAXC);
  if (phase1000 < 280) return oledStr(OS_MOON_FQ);
  if (phase1000 < 470) return oledStr(OS_MOON_WAXG);
  if (phase1000 < 530) return oledStr(OS_MOON_FULL);
  if (phase1000 < 720) return oledStr(OS_MOON_WANG);
  if (phase1000 < 780) return oledStr(OS_MOON_LQ);
  return oledStr(OS_MOON_WANC);
}

// Bhaskara integer cosine of 2*pi*(phase1000/1000), scaled to [-1000..1000], avoiding libm.
static int ICACHE_FLASH_ATTR moonCos1000(int phase1000) {
  int u = phase1000 <= 500 ? phase1000 : 1000 - phase1000;
  int sign = u <= 250 ? 1 : -1;
  int32_t a = u <= 250 ? u : 500 - u;
  int32_t a2 = a * a;
  return int(sign * ((62500L - a2) * 1000L / (62500L + a2 / 4)));
}

static void ICACHE_FLASH_ATTR drawMoonDisc(int cx, int cy, int r, int phase1000, int cos1000) {
  for (int dy = -r; dy <= r; ++dy) {
    int hw = r;
    while (hw > 0 && hw * hw + dy * dy > r * r) --hw;
    if (dy == -r || dy == r) {
      display.fillRect(cx - hw, cy + dy, hw * 2 + 1, 1, SSD1306_WHITE);
      continue;
    }
    display.fillRect(cx - hw, cy + dy, 1, 1, SSD1306_WHITE);
    display.fillRect(cx + hw, cy + dy, 1, 1, SSD1306_WHITE);
    int tx = (cos1000 * hw + (cos1000 >= 0 ? 500 : -500)) / 1000;
    int x0 = phase1000 < 500 ? cx + tx : cx - hw;
    int x1 = phase1000 < 500 ? cx + hw : cx - tx;
    if (x1 >= x0) display.fillRect(x0, cy + dy, x1 - x0 + 1, 1, SSD1306_WHITE);
  }
}

static uint8_t ICACHE_FLASH_ATTR firstHour() {
  uint8_t i = 0;
  while (i < forecast.count && timeIsSynced && forecast.hours[i].epoch <= getAsyncEpoch()) ++i;
  return i;
}

static uint8_t ICACHE_FLASH_ATTR firstDay() {
  uint32_t now = getAsyncEpoch();
  uint32_t today = (now + getTotalOffset(now)) / 86400;
  for (uint8_t i = timeIsSynced ? 0 : 1; i < 3; ++i) {
    const auto& day = forecast.days[i];
    if (day.valid && (!timeIsSynced || (day.epoch + getTotalOffset(day.epoch)) / 86400 >= today)) return i;
  }
  return 3;
}

static const ForecastDay* ICACHE_FLASH_ATTR dayAtOffset(int8_t offset) {
  if (!config.weather_enabled || !weather.valid) return nullptr;
  if (timeIsSynced) {
    uint32_t now = getAsyncEpoch();
    int32_t target = int32_t((now + getTotalOffset(now)) / 86400) + offset;
    for (const auto& day : forecast.days)
      if (day.epoch && int32_t((day.epoch + getTotalOffset(day.epoch)) / 86400) == target) return &day;
    return nullptr;
  }
  int index = 1 + offset;
  return (index >= 0 && index < 3 && forecast.days[index].epoch) ? &forecast.days[index] : nullptr;
}

static int ICACHE_FLASH_ATTR hpaToMmHg(float hpa) {
  return hpa > 0 ? int(hpa * 0.750062f + 0.5f) : -1;
}

static int ICACHE_FLASH_ATTR mapPressureY(float p, float minP, float maxP, int topY, int botY) {
  int y = botY - 3 - int((p - minP) / (maxP - minP) * float(botY - topY - 6) + 0.5f);
  return y < topY + 2 ? topY + 2 : y > botY - 2 ? botY - 2 : y;
}

static bool ICACHE_FLASH_ATTR hasPressureData() {
  if (!config.weather_enabled || !weather.valid) return false;
  if (weather.pressure > 0) return true;
  for (int8_t offset = -1; offset <= 1; ++offset) {
    const ForecastDay* day = dayAtOffset(offset);
    if (day && day->pressure > 0) return true;
  }
  return false;
}

void ICACHE_FLASH_ATTR wakeDisplay() {
  if (!displaySleeping) return;
  display.ssd1306_command(SSD1306_DISPLAYON);
  displaySleeping = false;
  displayDirty = true;
  lastModeSwitch = millis();
}

void ICACHE_FLASH_ATTR invalidateDisplay() { displayDirty = true; }

void ICACHE_FLASH_ATTR applyDisplaySettings() {
  // Legacy EEPROM may contain zero (previous firmware ignored brightness) or
  // values that bypassed form validation. Zero is a dim level, not screen-off.
  if (config.display_orientation > 3) config.display_orientation = 2;
  display.setRotation(config.display_orientation);
  display.setTextWrap(false);
  display.cp437(true);
  appliedBrightness = -1;
  applyBrightness(config.brightness);
  invalidateDisplay();
}

// All text uses explicit rectangles: GFX's implicit wrap must never move a
// heading into another screen region. Portrait has a 32px footer for long names.
void ICACHE_FLASH_ATTR updateDisplay() {
  display.clearDisplay();
  if (!timeIsSynced) {
    displayText("--:--", 0, footerTop(), 3);
    displayFooter(oledStr(wifiConnState == WIFI_CONN_CONNECTED ? OS_SYNC_NTP : OS_NO_WIFI));
  } else {
    unsigned long epoch = getAsyncEpoch();
    unsigned long local = epoch + getTotalOffset(epoch);
    int hours = (local / 3600) % 24;
    const bool pm = hours >= 12;
    if (!config.hour_format_24) hours = hours % 12 ? hours % 12 : 12;
    char value[32];
    snprintf(value, sizeof(value), "%02d%c%02d", hours, colonBlink ? ':' : ' ', int((local / 60) % 60));
    if (featureSettings.clock_weather && weather.valid) {
      const bool portrait = display.width() < 100;
      displayText(value, portrait ? 20 : 14, 24, portrait ? 2 : 3);
      char temperature[20];
      snprintf(temperature, sizeof(temperature), "%s%.0f%s", weather.stale ? "*" : "", displayTemperature(weather.temperature), temperatureUnit());
      displayText(temperature, portrait ? 76 : 48, portrait ? 24 : 16, 2);
      if (portrait) display.drawBitmap(24, 51, currentWeatherIcon(), 16, 16, SSD1306_WHITE);
      else display.drawBitmap(0, 48, currentWeatherIcon(), 16, 16, SSD1306_WHITE);
      if (!config.hour_format_24) displayText(pm ? "PM" : "AM", portrait ? 106 : 36, 8);
      time_t calendar = local; struct tm* date = gmtime(&calendar);
      snprintf(value, sizeof(value), "%02d.%02d", date->tm_mday, date->tm_mon + 1);
      displayText(value, 0, 8);
      if (!inTransition) display.display();
      return;
    }
    displayText(value, 0, footerTop(), 3);
    if (!config.hour_format_24) displayText(pm ? "PM" : "AM", footerTop() - 9, 8);
    time_t t = local;
    struct tm* date = gmtime(&t);
    snprintf(value, sizeof(value), "%s%s %02d.%02d", wifiConnState == WIFI_CONN_CONNECTED ? "" : "!",
             oledStr(OledStrId(OS_DAY_SUN + (date->tm_wday % 7))), date->tm_mday, date->tm_mon + 1);
    displayFooter(value, 2);
  }
  if (!inTransition) display.display();
}

void ICACHE_FLASH_ATTR displayWeather() {
  display.clearDisplay();
  if (!weather.valid) {
    displayText(oledStr(OS_NO_DATA), 0, footerTop(), 2);
    displayFooter(oledStr(display.width() < 100 ? OS_NO_READING : OS_WEATHER_NA));
  } else {
    if (weather.stale) {
      display.setTextSize(1);
      display.setCursor(0, 0);
      display.print('*');
    }
    displayFooter(config.city_name, 2);
    char value[16];
    snprintf(value, sizeof(value), "%.1f", displayTemperature(weather.temperature));
    if (display.width() < 100) {
      display.drawBitmap((display.width() - 16) / 2, 12, currentWeatherIcon(), 16, 16, SSD1306_WHITE);
      displayText(value, 36, 24, 2);
      displayText(temperatureUnit(), 64, 8);
    } else {
      display.drawBitmap(0, 16, currentWeatherIcon(), 16, 16, SSD1306_WHITE);
      uint8_t size = strlen(value) > 4 ? 2 : 3;
      int width = strlen(value) * 6 * size;
      // Reserve the 16px icon, a 6px gap, and 12px for the unit.
      int x = 22 + (display.width() - 22 - width - 12) / 2;
      int y = (footerTop() - 8 * size) / 2;
      display.setTextSize(size);
      display.setCursor(x, y);
      display.print(value);
      display.setTextSize(1);
      drawDisplayGlyph(0xB0, x + width, y, 1);
      drawDisplayGlyph(featureSettings.temperature_unit ? 'F' : 'C', x + width + 6, y, 1);
    }
  }
  if (!inTransition) display.display();
}

void ICACHE_FLASH_ATTR displaySunTimes() {
  display.clearDisplay();
  if (sunTimes.lastDay == -1) {
    displayText("--:--", 0, footerTop(), 3);
    displayFooter(oledStr(display.width() < 100 ? OS_SUN_NA_SHORT : OS_SUN_NA));
  } else {
    const bool portrait = display.width() < 100;
    // Small explicit labels stay unambiguous on both orientations.
    // Landscape uses native sun/horizon glyphs beside the large time digits.
    char line[48];
    if (portrait) {
      displayText(oledStr(OS_SUNRISE), 4, 8);
      displayText(sunTimes.sunrise, 16, 24, 2);
      displayText(oledStr(OS_SUNSET), 48, 8);
      displayText(sunTimes.sunset, 60, 24, 2);
    } else {
      display.setTextSize(2);
      display.drawBitmap(22, 4, sunriseIcon, 16, 16, SSD1306_WHITE);
      display.drawBitmap(22, 28, sunsetIcon, 16, 16, SSD1306_WHITE);
      display.setCursor(46, 4); display.print(sunTimes.sunrise);
      display.setCursor(46, 28); display.print(sunTimes.sunset);
    }
    int minutes = sunTimes.sunsetMinutes - sunTimes.sunriseMinutes;
    snprintf(line, sizeof(line), "%s %d%s %d%s", oledStr(OS_DAY), minutes / 60, oledStr(OS_H_UNIT), minutes % 60, oledStr(OS_M_UNIT));
    if (featureSettings.sun_countdown && timeIsSynced) {
      uint32_t now = getAsyncEpoch();
      uint32_t soonest = 0;
      bool rising = false;
      for (const auto& day : forecast.days) for (int event = 0; event < 2; ++event) {
        uint32_t epoch = event ? day.sunset : day.sunrise;
        if (epoch > now && (!soonest || epoch < soonest)) { soonest = epoch; rising = !event; }
      }
      if (soonest) snprintf(line, sizeof(line), "%s %u%s %u%s", oledStr(rising ? OS_TO_RISE : OS_TO_SET),
                            unsigned((soonest - now) / 3600), oledStr(OS_H_UNIT),
                            unsigned((soonest - now) / 60 % 60), oledStr(OS_M_UNIT));
    }
    displayFooter(line);
  }
  if (!inTransition) display.display();
}

static void ICACHE_FLASH_ATTR displayHeader(OledStrId id, bool stale, int height) {
  char buf[48];
  snprintf(buf, sizeof(buf), "%s%s", oledStr(id), stale ? " *" : "");
  displayText(buf, 0, height);
}

static void ICACHE_FLASH_ATTR displayExtra(uint8_t mode) {
  display.clearDisplay();
  const bool portrait = display.width() < 100;
  char line[64];
  const int body = portrait ? 24 : 17;
  if (mode == SCREEN_COUNT) {
    displayText(externalCard.title, 0, portrait ? 24 : 16);
    displayText(externalCard.value, body + 4, portrait ? 56 : 24, 3);
    displayFooter(externalCard.unit, 2);
  } else if (mode == UV_SCREEN) {
    displayHeader(weather.stale ? OS_UV_HDR_STALE : OS_UV_HDR, weather.stale, portrait ? 24 : 8);
    float uv = forecastUV(0);
    int index = int(uv + 0.5f); // international index categories use whole numbers
    if (uv >= 0) snprintf(line, sizeof(line), "%d", index);
    else strcpy(line, "--");
    displayText(line, portrait ? 32 : 12, 24, 3);
    displayText(uv >= 0 ? uvLevel(index) : oledStr(OS_NO_FORECAST), portrait ? 68 : 38, portrait ? 24 : 8);
    float tomorrow = forecastUV(1);
    if (tomorrow >= 0) snprintf(line, sizeof(line), "%s %d", oledStr(OS_TOMORROW), int(tomorrow + 0.5f));
    else snprintf(line, sizeof(line), "%s --", oledStr(OS_TOMORROW));
    displayFooter(line);
  } else if (mode == 3) {
    displayHeader(OS_OUTDOOR, weather.stale, 8);
    snprintf(line, sizeof(line), "%.0f%s", displayTemperature(weather.temperature), temperatureUnit());
    displayText(line, body, 24, 3);
    if (weather.comfortValid) snprintf(line, sizeof(line), "%s %.0f%s", oledStr(OS_FEELS), displayTemperature(weather.feelsLike), temperatureUnit());
    else snprintf(line, sizeof(line), "%s --", oledStr(OS_FEELS));
    displayText(line, portrait ? 60 : 44, portrait ? 24 : 8);
    if (weather.humidity >= 0) snprintf(line, sizeof(line), "%s %d%%", oledStr(OS_HUMIDITY), weather.humidity);
    else snprintf(line, sizeof(line), "%s --", oledStr(OS_HUMIDITY));
    displayFooter(line);
  } else if (mode == 4) {
    snprintf(line, sizeof(line), "%s %s", oledStr(OS_RAIN), weather.stale ? "*" : "/ %");
    displayText(line, 0, 8);
    uint8_t start = firstHour();
    for (uint8_t row = 0; row < 3 && start + row < forecast.count; ++row) {
      const auto& hour = forecast.hours[start + row];
      unsigned end = (hour.epoch + getTotalOffset(hour.epoch)) / 3600 % 24;
      char chance[8] = "--";
      if (hour.rain >= 0) snprintf(chance, sizeof(chance), "%d%%", hour.rain);
      snprintf(line, sizeof(line), "%02u-%02u", (end + 23) % 24, end);
      if (portrait) {
        displayText(line, body + row * 28, 8);
        displayText(chance, body + row * 28 + 9, 16, 2);
      } else {
        int y = 14 + row * 17;
        display.setTextSize(1); display.setCursor(6, y + 4); display.print(line);
        display.setTextSize(2); display.setCursor(120 - strlen(chance) * 12, y); display.print(chance);
      }
    }
  } else if (mode == 5) {
    snprintf(line, sizeof(line), "%s %s%s", oledStr(OS_MINMAX), temperatureUnit(), weather.stale ? " *" : "");
    displayText(line, 0, portrait ? 16 : 8);
    uint8_t start = firstDay();
    for (uint8_t row = 0; row < 2 && start + row < 3; ++row) {
      const auto& day = forecast.days[start + row];
      if (!day.valid) continue;
      time_t local = day.epoch + getTotalOffset(day.epoch); struct tm* date = gmtime(&local);
      snprintf(line, sizeof(line), "%02d.%02d", date->tm_mday, date->tm_mon + 1);
      if (portrait) displayText(line, body + row * 38, 8);
      else { display.setTextSize(1); display.setCursor(2, 18 + row * 17); display.print(line); }
      snprintf(line, sizeof(line), "%.0f/%.0f", displayTemperature(day.low), displayTemperature(day.high));
      if (portrait) displayText(line, body + 10 + row * 38, 24, 2);
      else {
        uint8_t size = strlen(line) <= 7 ? 2 : 1;
        display.setTextSize(size); display.setCursor(40 + (88 - strlen(line) * 6 * size) / 2, 14 + row * 17);
        display.print(line);
      }
    }
    if (start < 3 && forecast.days[start].uv >= 0) {
      snprintf(line, sizeof(line), "%s %.1f", oledStr(OS_UV_MAX), forecast.days[start].uv);
      displayFooter(line);
    }
  } else if (mode == 6) {
    displayHeader(OS_WIND, weather.stale, 8);
    float speed = weather.windspeed;
    const char* unit = oledStr(OS_KMH);
    if (featureSettings.wind_unit == 1) { speed /= 3.6f; unit = oledStr(OS_MS); }
    if (featureSettings.wind_unit == 2) { speed *= 0.621371f; unit = oledStr(OS_MPH); }
    snprintf(line, sizeof(line), "%.0f", speed); displayText(line, body, 24, 3);
    snprintf(line, sizeof(line), "%s %s",
             weather.windDirection < 0 ? "--" : oledStr(OledStrId(OS_DIR_N + ((weather.windDirection + 22) / 45) % 8)),
             unit);
    displayFooter(line, 2);
  } else if (mode == PRESSURE_SCREEN) {
    float val[3] = {-1, -1, -1}, lo[3] = {-1, -1, -1}, hi[3] = {-1, -1, -1};
    int mm[3] = {-1, -1, -1};
    float minP = 1e6f, maxP = -1e6f;
    for (uint8_t i = 0; i < 3; ++i) {
      const ForecastDay* day = dayAtOffset(int8_t(i) - 1);
      val[i] = (i == 1 && weather.pressure > 0) ? weather.pressure : (day && day->pressure > 0 ? day->pressure : -1);
      lo[i] = day && day->pressureMin > 0 ? day->pressureMin : val[i];
      hi[i] = day && day->pressureMax > 0 ? day->pressureMax : val[i];
      if (val[i] > 0) {
        if (val[i] < lo[i]) lo[i] = val[i];
        if (val[i] > hi[i]) hi[i] = val[i];
        mm[i] = hpaToMmHg(val[i]);
        if (lo[i] < minP) minP = lo[i];
        if (hi[i] > maxP) maxP = hi[i];
      }
    }
    if (maxP < minP) { minP = 1005; maxP = 1021; }
    if (maxP - minP < 8.0f) {
      float mid = (minP + maxP) * 0.5f;
      minP = mid - 4.0f; maxP = mid + 4.0f;
    }
    const int topY = portrait ? 20 : 17;
    const int botY = portrait ? 52 : 41;
    const int xs[3] = {portrait ? 10 : 21, portrait ? 32 : 64, portrait ? 54 : 107};
    displayHeader(portrait ? OS_PRESSURE : OS_PRESSURE_MM, weather.stale, portrait ? 16 : 14);
    for (int x = portrait ? 2 : 6; x <= (portrait ? 61 : 121); x += 3)
      display.fillRect(x, botY + 2, 1, 1, SSD1306_WHITE);
    int py[3] = {-1, -1, -1};
    for (uint8_t i = 0; i < 3; ++i) {
      if (val[i] <= 0) continue;
      py[i] = mapPressureY(val[i], minP, maxP, topY, botY);
      int yHi = mapPressureY(hi[i], minP, maxP, topY, botY);
      int yLo = mapPressureY(lo[i], minP, maxP, topY, botY);
      if (yLo > yHi) display.fillRect(xs[i], yHi, 1, yLo - yHi + 1, SSD1306_WHITE);
    }
    for (uint8_t i = 0; i < 2; ++i) {
      uint8_t j = i + 1;
      if (py[i] < 0) continue;
      if (py[j] < 0 && i == 0 && py[2] >= 0) j = 2;
      if (py[j] >= 0) {
        int dx = xs[j] - xs[i], dy = py[j] - py[i];
        for (int s = 0; s <= dx; ++s)
          display.fillRect(xs[i] + s, py[i] + (dy * s + (dy >= 0 ? dx / 2 : -dx / 2)) / dx, 1, 2, SSD1306_WHITE);
      }
    }
    for (uint8_t i = 0; i < 3; ++i) {
      if (py[i] < 0) continue;
      int r = i == 1 ? 2 : 1;
      display.fillRect(xs[i] - r, py[i] - r, r * 2 + 1, r * 2 + 1, SSD1306_WHITE);
    }
    const OledStrId ids[3] = {OS_YEST_S, OS_TODAY_S, OS_TOM_S};
    if (portrait) {
      for (uint8_t i = 0; i < 3; ++i) {
        if (mm[i] > 0) snprintf(line, sizeof(line), "%s %3d", oledStr(ids[i]), mm[i]);
        else snprintf(line, sizeof(line), "%s ---", oledStr(ids[i]));
        displayText(line, 58 + i * 14, 12);
      }
      displayText(oledStr(OS_MMHG), 104, 24);
    } else {
      for (uint8_t i = 0; i < 3; ++i) {
        drawDisplayCentered(oledStr(ids[i]), xs[i], 46);
        if (mm[i] > 0) snprintf(line, sizeof(line), "%d", mm[i]);
        else strcpy(line, "---");
        drawDisplayCentered(line, xs[i], 56);
      }
    }
  } else if (mode == MOON_SCREEN) {
    uint32_t now = getAsyncEpoch();
    uint32_t age = (now > 947182440UL ? now - 947182440UL : 0UL) % 2551443UL;
    int phase1000 = int(age / 2551UL);
    if (phase1000 > 999) phase1000 = 999;
    int cos1000 = moonCos1000(phase1000);
    int illum = (1000 - cos1000 + 10) / 20;
    char pct[8], dayTxt[24];
    snprintf(pct, sizeof(pct), "%d%%", illum);
    snprintf(dayTxt, sizeof(dayTxt), "%s %d/29", oledStr(OS_DAY), int(age / 86400UL) + 1);
    displayText(oledStr(OS_MOON_HDR), 0, portrait ? 16 : 14);
    drawMoonDisc(portrait ? 32 : 26, portrait ? 38 : 32, portrait ? 15 : 13, phase1000, cos1000);
    if (portrait) {
      displayText(pct, 60, 18, 2);
      displayText(dayTxt, 82, 10);
      displayFooter(moonPhaseName(phase1000));
    } else {
      drawDisplayCentered(pct, 86, 20, 2);
      drawDisplayCentered(dayTxt, 86, 39, 1);
      displayText(moonPhaseName(phase1000), 52, 12);
    }
  } else if (mode == AQI_SCREEN) {
    char pm25[16], pm10[16];
    if (weather.pm25 >= 0) snprintf(pm25, sizeof(pm25), "PM2.5:%d", int(weather.pm25 + 0.5f));
    else strcpy(pm25, "PM2.5:--");
    if (weather.pm10 >= 0) snprintf(pm10, sizeof(pm10), "PM10:%d", int(weather.pm10 + 0.5f));
    else strcpy(pm10, "PM10:--");
    displayHeader(portrait ? OS_AQI_SHORT : OS_AQI_HDR, weather.aqiStale, portrait ? 16 : 14);
    snprintf(line, sizeof(line), "%d", weather.aqi);
    uint8_t sz = weather.aqi >= 100 ? 2 : 3;
    if (portrait) {
      displayText(line, 18, 26, sz);
      displayText(aqiLevel(weather.aqi), 46, 18);
      displayText(pm25, 68, 10);
      displayText(pm10, 80, 10);
      displayFooter(oledStr(OS_UGM3));
    } else {
      drawDisplayCentered(line, 28, sz == 3 ? 21 : 25, sz);
      drawDisplayCentered(pm25, 92, 20, 1);
      drawDisplayCentered(pm10, 92, 31, 1);
      drawDisplayCentered(oledStr(OS_UGM3), 92, 41, 1);
      displayText(aqiLevel(weather.aqi), 52, 12);
    }
  }
  if (!inTransition) display.display();
}

static void ICACHE_FLASH_ATTR drawMode(uint8_t mode) {
  switch (mode) {
    case 0: updateDisplay(); break;
    case 1: displayWeather(); break;
    case 2: displaySunTimes(); break;
    default: displayExtra(mode); break;
  }
}

bool ICACHE_FLASH_ATTR controlDisplay(const char* action, int screen) {
  if (!strcmp(action, "resume")) displayPaused = false;
  else if (!strcmp(action, "hold")) displayPaused = true;
  else if (!strcmp(action, "show")) {
    if (screen < 0 || screen >= DISPLAY_MODE_COUNT || !isModeEnabled(uint8_t(screen))) return false;
    displayMode = screen; displayPaused = true;
  } else if (!strcmp(action, "next")) {
    for (uint8_t i = 1; i <= DISPLAY_MODE_COUNT; ++i) {
      uint8_t next = (displayMode + i) % DISPLAY_MODE_COUNT;
      if (isModeEnabled(next)) { displayMode = next; break; }
    }
  } else return false;
  inTransition = false; lastModeSwitch = millis(); invalidateDisplay();
  return true;
}

// Apply dissolve effect with optional drift (Thanos-style)
void ICACHE_FLASH_ATTR applyDissolveEffect(uint8_t hidePercent, bool withDrift) {
  // Apply drift effect - shift buffer to the right
  if (withDrift && hidePercent > 10) {
    uint8_t* buffer = display.getBuffer();
    // SSD1306 buffer: 8 pages (8 rows each), 128 bytes per page
    for (int page = 0; page < 8; page++) {
      int pageOffset = page * SCREEN_WIDTH;
      // Shift right by 2 pixels per frame
      for (int x = SCREEN_WIDTH - 1; x > 1; x--) {
        buffer[pageOffset + x] = buffer[pageOffset + x - 2];
      }
      buffer[pageOffset] = 0;
      buffer[pageOffset + 1] = 0;
    }
  }

  // Direct byte masks: no random calls, duplicate work, or drawPixel overhead.
  const uint16_t threshold = uint32_t(hidePercent) * 8192U / 100U;
  uint8_t* buffer = display.getBuffer();
  for (uint16_t i = 0; i < 1024; ++i) {
    uint8_t mask = 0;
    for (uint8_t bit = 0; bit < 8; ++bit) {
      if (dissolveRank(i * 8 + bit) >= threshold) mask |= 1U << bit;
    }
    buffer[i] &= mask;
  }

  display.display();
}

// Display rotation with dissolve transition
void ICACHE_FLASH_ATTR updateDisplayRotation() {
  if (maintenanceCodeVisible()) return;
  unsigned long now = millis();
  if (ipDisplayUntil != 0) {
    if (uint32_t(now - ipDisplayUntil) >= 0x80000000UL) return;
    ipDisplayUntil = 0;
    invalidateDisplay();
  }
  bool night = isNightModeActive();
  if (night && !featureSettings.night_action) {
    if (!displaySleeping) display.ssd1306_command(SSD1306_DISPLAYOFF);
    displaySleeping = true;
    inTransition = false;
    return;
  }
  wakeDisplay();
  applyBrightness(night ? featureSettings.night_brightness : config.brightness);
  if (!isModeEnabled(displayMode)) { displayMode = 0; inTransition = false; invalidateDisplay(); }
  if (inTransition && !isModeEnabled(nextDisplayMode)) { inTransition = false; invalidateDisplay(); }
  uint8_t duration = displayMode == UV_SCREEN ? featureSettings.screen_uv_sec :
    displayMode == PRESSURE_SCREEN ? featureSettings.screen_pressure_sec :
    displayMode == MOON_SCREEN ? featureSettings.screen_moon_sec :
    displayMode == AQI_SCREEN ? featureSettings.screen_aqi_sec :
    displayMode < SCREEN_COUNT ? featureSettings.seconds[displayMode] : 0;
  unsigned long interval = (duration ? duration : config.display_rotation_sec) * 1000UL;

  // Handle active dissolve transition (two phases)
  if (inTransition) {
    unsigned long elapsed = now - transitionStart;

    if (elapsed >= DISSOLVE_DURATION) {
      displayMode = nextDisplayMode;
      inTransition = false;
      lastModeSwitch = now;
      invalidateDisplay();
      return;
    }

    if (now - lastDissolveFrame < DISSOLVE_FRAME_INTERVAL) {
      return;
    }
    lastDissolveFrame = now;

    uint8_t currentMode;
    uint8_t hidePercent;
    unsigned long halfDuration = DISSOLVE_DURATION / 2;
    bool isDriftPhase;

    if (elapsed < halfDuration) {
      // Phase 1: dissolve OUT old content
      currentMode = displayMode;
      hidePercent = (elapsed * 100) / halfDuration;
      isDriftPhase = true;
    } else {
      // Phase 2: dissolve IN new content
      currentMode = nextDisplayMode;
      unsigned long phase2Elapsed = elapsed - halfDuration;
      hidePercent = 100 - (phase2Elapsed * 100) / halfDuration;
      isDriftPhase = false;
    }

    drawMode(currentMode);

    applyDissolveEffect(hidePercent, isDriftPhase);
    return;
  }

  // Check if time to switch modes
  if (!displayPaused && now - lastModeSwitch > interval) {
    uint8_t attempts = 0;
    nextDisplayMode = displayMode;
    do {
      nextDisplayMode = (nextDisplayMode + 1) % DISPLAY_MODE_COUNT;
      attempts++;
      if (attempts >= DISPLAY_MODE_COUNT) {
        nextDisplayMode = 0;
        break;
      }
    } while (!isModeEnabled(nextDisplayMode));

    if (nextDisplayMode == displayMode) {
      lastModeSwitch = now;
      return;
    }
    inTransition = featureSettings.dissolve;
    if (!inTransition) { displayMode = nextDisplayMode; invalidateDisplay(); }
    transitionStart = now;
    lastModeSwitch = now;
    lastDissolveFrame = 0;
    return;
  }

  // Static screens only change on new data/settings. The clock blinks at 2 Hz.
  static unsigned long lastClockFrame = 0;
  if (!isModeEnabled(displayMode)) {
    displayMode = 0;
    displayDirty = true;
  }
  unsigned long refreshInterval = displayMode == 0 ? 500 : 60000;
  if (!displayDirty && uint32_t(now - lastClockFrame) < refreshInterval) return;
  displayDirty = false;
  lastClockFrame = now;
  drawMode(displayMode);
}

// Check if display mode is enabled
bool ICACHE_FLASH_ATTR isModeEnabled(uint8_t mode) {
  switch(mode) {
    case 0: return true;  // Time always enabled
    case 1: return config.show_weather && weather.valid;
    case 2: return config.show_sunrise_sunset && sunTimes.lastDay != -1;
    case 3: return featureSettings.show_comfort && weather.valid;
    case 4: return featureSettings.show_rain && firstHour() < forecast.count;
    case 5: return featureSettings.show_daily && firstDay() < 3;
    case 6: return featureSettings.show_wind && weather.valid;
    case SCREEN_COUNT: return externalCardActive();
    case UV_SCREEN: return featureSettings.show_uv && forecastUV(0) >= 0;
    case PRESSURE_SCREEN: return featureSettings.show_pressure && hasPressureData();
    case MOON_SCREEN: return featureSettings.show_moon && timeIsSynced;
    case AQI_SCREEN: return featureSettings.show_aqi && config.weather_enabled && weather.aqi >= 0;
  }
  return false;
}

// Clear display
void ICACHE_FLASH_ATTR clearDisplay() {
  display.clearDisplay();
  display.display();
}

// Explicit test screen; OTA has its own label and percent unit.
void ICACHE_FLASH_ATTR showNumber(int num, bool leadingZeros) {
  wakeDisplay();
  display.clearDisplay();
  char value[16];
  snprintf(value, sizeof(value), leadingZeros ? "%04d" : "%d", num);
  displayText(value, 0, display.height(), 3);
  display.display();
}

void ICACHE_FLASH_ATTR showUpdateProgress(int percent) {
  wakeDisplay();
  display.clearDisplay();
  char value[8];
  snprintf(value, sizeof(value), "%d%%", percent < 0 ? 0 : percent > 100 ? 100 : percent);
  displayText(value, 0, footerTop(), 3);
  displayFooter(oledStr(OS_UPDATING));
  display.display();
}

void ICACHE_FLASH_ATTR showNoWiFi(unsigned long nextRetrySeconds) {
  if (maintenanceCodeVisible() || isNightModeActive()) return;
  display.clearDisplay();
  displayText(oledStr(OS_NO_WIFI), 0, footerTop(), 2);
  char retry[48];
  snprintf(retry, sizeof(retry), "%s %lu %s", oledStr(OS_RETRY),
           nextRetrySeconds < 60 ? nextRetrySeconds : nextRetrySeconds / 60,
           oledStr(nextRetrySeconds < 60 ? OS_SEC : OS_MIN));
  displayFooter(retry);
  display.display();
}

// Startup is a single frame: no delay or extra animation before initialization.
void ICACHE_FLASH_ATTR showStartupAnimation() {
  display.clearDisplay();
  displayText("TJ-56", 0, footerTop() / 2, 2);
  displayText(oledStr(OS_CLOCK_NAME), footerTop() / 2, footerTop() / 2);
  displayFooter("v" FIRMWARE_VERSION);
  display.display();
}

void ICACHE_FLASH_ATTR showWiFiConnecting(int step) {
  display.clearDisplay();
  displayText("Wi-Fi", 0, footerTop() / 2, 2);
  const uint8_t phase = uint8_t(step < 0 ? 0 : step % 3);
  display.drawBitmap((display.width() - 24) / 2, (footerTop() * 3 / 4) - 8,
                     wifiConnectingFrames[phase], 24, 16, SSD1306_WHITE);
  displayFooter(oledStr(OS_CONNECTING));
  display.display();
}

void ICACHE_FLASH_ATTR showConnected() {
  if (maintenanceCodeVisible() || isNightModeActive()) return;
  display.clearDisplay();
  String ssid = WiFi.SSID();
  displayText(ssid.c_str(), 0, footerTop() / 2);
  IPAddress ip = WiFi.localIP();
  char address[16];
  snprintf(address, sizeof(address), "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
  displayText(address, footerTop() / 2, footerTop() / 2, 2);
  displayFooter(oledStr(OS_OK));
  display.display();
  ipDisplayUntil = millis() + 2000UL;
}

// The AP name and password must fit even in portrait; break only the visual
// representation. These strings are the actual setup network credentials.
void ICACHE_FLASH_ATTR showSetupScreen(bool afterReset) {
  display.clearDisplay();
  const bool portrait = display.width() < 100;
  displayText(oledStr(afterReset ? OS_WIFI_RESET : OS_SETUP), 0, portrait ? 24 : 16, 2);
  displayText("TJ56654-Setup", portrait ? 32 : 20, portrait ? 24 : 12);
  char pass[32];
  snprintf(pass, sizeof(pass), "%s 12345678", oledStr(OS_PASS));
  displayText(pass, portrait ? 64 : 36, portrait ? 24 : 12);
  displayFooter(oledStr(OS_CONNECT_WIFI));
  display.display();
}

void ICACHE_FLASH_ATTR showIP() { showConnected(); }
