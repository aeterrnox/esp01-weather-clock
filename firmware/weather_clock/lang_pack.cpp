#include "globals.h"
#include "lang_pack.h"
#include <flash_hal.h>

static constexpr uint32_t LANG_PACK_MAGIC = 0x4C4E4731UL; // "LNG1"
static constexpr uint32_t LANG_SECTOR_SIZE = 4096UL;
static constexpr uint32_t LANG_OLED_MAX = 1536UL;
static constexpr uint32_t LANG_WEB_MAX = 24576UL;

struct LangPackHeader {
  uint32_t magic;
  uint32_t oledLength;
  uint32_t webLength;
  uint32_t checksum;
};

static constexpr char oledDefaultsPacked[] PROGMEM =
  "Вс\0Пн\0Вт\0Ср\0Чт\0Пт\0Сб\0"
  "С\0СВ\0В\0ЮВ\0Ю\0ЮЗ\0З\0СЗ\0"
  "Низкий\0Умеренный\0Высокий\0Очень выс.\0Экстрем.\0"
  "Хорошо\0Нормально\0Умеренно\0Плохо\0Очень плохо\0Опасно\0"
  "Новолуние\0Раст. серп\0" "1-я четв.\0Раст. луна\0Полнолуние\0Убыв. луна\0" "3-я четв.\0Убыв. серп\0"
  "Синхр. NTP...\0Нет Wi-Fi\0Нет данных\0Нет погоды\0Погода недоступна\0"
  "Нет данных о солнце\0Нет данных\0Восход\0Закат\0День\0До восх.\0До зак.\0"
  "ч\0м\0УФ макс. сегодня\0УФ макс.\0Нет прогноза\0Завтра\0"
  "На улице\0Ощущ.\0Влажность\0Дождь\0Мин/макс\0УФ макс.\0"
  "Ветер\0км/ч\0м/с\0миль/ч\0"
  "Давление\0Давление, мм\0Вч\0Сег\0Зав\0мм рт.ст.\0"
  "Фаза Луны\0Воздух (AQI)\0Воздух\0мкг/м3\0"
  "Обновление\0Повтор ч/з\0сек\0мин\0Погодные часы\0Соединение\0Готово\0"
  "Сброс WiFi\0Настройка\0Пароль:\0Подкл. к Wi-Fi\0PIN обновл./сброса\0Показан на 30 сек.\0";

template <size_t N>
static constexpr size_t countPackedStrings(const char (&s)[N]) {
  size_t c = 0;
  for (size_t i = 0; i + 1 < N; ++i) if (s[i] == '\0') ++c;
  return c;
}
static_assert(countPackedStrings(oledDefaultsPacked) == OLED_STR_COUNT, "oledDefaultsPacked count mismatch");

alignas(4) static char oledBuf[LANG_OLED_MAX];
static const char* oledPtr[OLED_STR_COUNT];
static uint32_t webLangLength = 0;

static uint32_t ICACHE_FLASH_ATTR langFlashBase() {
  return uint32_t(FS_start) - 0x40200000UL;
}

static uint32_t ICACHE_FLASH_ATTR fnvUpdate(uint32_t h, const uint8_t* data, size_t len) {
  for (size_t i = 0; i < len; ++i) { h ^= data[i]; h *= 16777619UL; }
  return h;
}

static void ICACHE_FLASH_ATTR indexOledTable(uint32_t len) {
  uint32_t pos = 0;
  for (uint8_t i = 0; i < OLED_STR_COUNT; ++i) {
    oledPtr[i] = pos < len ? oledBuf + pos : "";
    while (pos < len && oledBuf[pos] != '\0') ++pos;
    if (pos < len) ++pos;
  }
}

static void ICACHE_FLASH_ATTR loadDefaultOled() {
  constexpr size_t n = sizeof(oledDefaultsPacked) - 1;
  memcpy_P(oledBuf, oledDefaultsPacked, n);
  indexOledTable(n);
}

const char* ICACHE_FLASH_ATTR oledStr(OledStrId id) {
  return id < OLED_STR_COUNT && oledPtr[id] ? oledPtr[id] : "";
}

static uint32_t ICACHE_FLASH_ATTR hashFlashWeb(uint32_t h, uint32_t len) {
  const uint32_t base = langFlashBase() + LANG_SECTOR_SIZE;
  alignas(4) uint8_t chunk[256];
  for (uint32_t off = 0; off < len; ) {
    uint32_t n = len - off > sizeof(chunk) ? sizeof(chunk) : len - off;
    ESP.flashRead(base + off, reinterpret_cast<uint32_t*>(chunk), (n + 3UL) & ~3UL);
    h = fnvUpdate(h, chunk, n);
    off += n;
  }
  return h;
}

void ICACHE_FLASH_ATTR loadLanguagePack() {
  loadDefaultOled();
  webLangLength = 0;
  const uint32_t base = langFlashBase();
  if (uint32_t(FS_end) - uint32_t(FS_start) < LANG_SECTOR_SIZE + LANG_WEB_MAX) return;
  alignas(4) LangPackHeader hdr;
  if (!ESP.flashRead(base, reinterpret_cast<uint32_t*>(&hdr), sizeof(hdr))) return;
  if (hdr.magic != LANG_PACK_MAGIC || hdr.oledLength > LANG_OLED_MAX || hdr.webLength > LANG_WEB_MAX) return;

  uint32_t h = 2166136261UL;
  if (hdr.oledLength) {
    if (!ESP.flashRead(base + sizeof(hdr), reinterpret_cast<uint32_t*>(oledBuf), (hdr.oledLength + 3UL) & ~3UL)) {
      loadDefaultOled(); return;
    }
    h = fnvUpdate(h, reinterpret_cast<const uint8_t*>(oledBuf), hdr.oledLength);
  }
  if (hashFlashWeb(h, hdr.webLength) != hdr.checksum) { loadDefaultOled(); return; }
  if (hdr.oledLength && oledBuf[hdr.oledLength - 1] == '\0') indexOledTable(hdr.oledLength);
  else loadDefaultOled();
  webLangLength = hdr.webLength;
}

static const char CT_JSON[] = "application/json; charset=utf-8";
static const char CT_TEXT[] = "text/plain; charset=utf-8";

static bool ICACHE_FLASH_ATTR writeLangSector(uint32_t sector, const void* buf) {
  return ESP.flashEraseSector(sector) &&
         ESP.flashWrite(sector * LANG_SECTOR_SIZE, reinterpret_cast<const uint32_t*>(buf), LANG_SECTOR_SIZE);
}

static void ICACHE_FLASH_ATTR handleGetLangWeb() {
  if (!webLangLength) { server.send(200, CT_JSON, F("{}")); return; }
  const uint32_t base = langFlashBase() + LANG_SECTOR_SIZE;
  server.sendHeader("Cache-Control", "no-cache");
  server.setContentLength(webLangLength);
  server.send(200, CT_JSON, F(""));
  alignas(4) char chunk[256];
  for (uint32_t off = 0; off < webLangLength; ) {
    uint32_t n = webLangLength - off > sizeof(chunk) ? sizeof(chunk) : webLangLength - off;
    ESP.flashRead(base + off, reinterpret_cast<uint32_t*>(chunk), (n + 3UL) & ~3UL);
    server.sendContent(chunk, n);
    off += n;
  }
}

static void ICACHE_FLASH_ATTR handleGetLangOled() {
  server.sendHeader("Cache-Control", "no-cache");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, CT_JSON, F(""));
  server.sendContent("[");
  for (uint8_t i = 0; i < OLED_STR_COUNT; ++i) {
    char buf[96];
    size_t pos = 0;
    if (i) buf[pos++] = ',';
    buf[pos++] = '"';
    for (const char* p = oledStr(OledStrId(i)); *p && pos < sizeof(buf) - 4; ++p) {
      if (*p == '"' || *p == '\\') buf[pos++] = '\\';
      if (uint8_t(*p) >= 32) buf[pos++] = *p;
    }
    buf[pos++] = '"';
    server.sendContent(buf, pos);
  }
  server.sendContent("]");
  server.sendContent("");
}

static void ICACHE_FLASH_ATTR handleResetLang() {
  ESP.flashEraseSector(langFlashBase() / LANG_SECTOR_SIZE);
  loadLanguagePack();
  invalidateDisplay();
  server.send(200, CT_JSON, F("{\"status\":\"ok\"}"));
}

struct LangUploadState {
  uint8_t* sectorBuf;
  uint8_t* oledTemp;
  uint32_t sectorUsed, webWritten, oledWritten;
  uint8_t nextSector;
  bool active, inWeb, inOled, failed;
};
static LangUploadState langUp;

static void ICACHE_FLASH_ATTR langUpCleanup() {
  free(langUp.sectorBuf);
  free(langUp.oledTemp);
  memset(&langUp, 0, sizeof(langUp));
}

static bool ICACHE_FLASH_ATTR langUpFlushSector() {
  if (!langUp.sectorUsed) return true;
  if (!writeLangSector(langFlashBase() / LANG_SECTOR_SIZE + langUp.nextSector++, langUp.sectorBuf)) {
    langUp.failed = true;
    return false;
  }
  langUp.sectorUsed = 0;
  return true;
}

static void ICACHE_FLASH_ATTR handlePostLangUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (!langUp.active) { langUpCleanup(); langUp.active = true; langUp.nextSector = 1; }
    if (langUp.failed) return;
    langUp.inWeb = up.name == "web";
    langUp.inOled = up.name == "oled";
    if (langUp.inWeb && !langUp.sectorBuf && !(langUp.sectorBuf = static_cast<uint8_t*>(malloc(LANG_SECTOR_SIZE)))) langUp.failed = true;
    if (langUp.inOled && !langUp.oledTemp && !(langUp.oledTemp = static_cast<uint8_t*>(malloc(LANG_OLED_MAX)))) langUp.failed = true;
  } else if (up.status == UPLOAD_FILE_WRITE && up.currentSize && !langUp.failed) {
    if (langUp.inOled && langUp.oledTemp) {
      if (langUp.oledWritten + up.currentSize > LANG_OLED_MAX) { langUp.failed = true; return; }
      memcpy(langUp.oledTemp + langUp.oledWritten, up.buf, up.currentSize);
      langUp.oledWritten += up.currentSize;
    } else if (langUp.inWeb && langUp.sectorBuf) {
      if (langUp.webWritten + up.currentSize > LANG_WEB_MAX) { langUp.failed = true; return; }
      for (size_t off = 0; off < up.currentSize; ) {
        size_t take = LANG_SECTOR_SIZE - langUp.sectorUsed;
        if (take > up.currentSize - off) take = up.currentSize - off;
        memcpy(langUp.sectorBuf + langUp.sectorUsed, up.buf + off, take);
        langUp.sectorUsed += take; off += take;
        if (langUp.sectorUsed == LANG_SECTOR_SIZE && !langUpFlushSector()) return;
      }
      langUp.webWritten += up.currentSize;
    }
  } else if (up.status == UPLOAD_FILE_END) {
    if (langUp.inWeb && langUp.sectorBuf && langUp.sectorUsed) {
      memset(langUp.sectorBuf + langUp.sectorUsed, 0xFF, LANG_SECTOR_SIZE - langUp.sectorUsed);
      langUpFlushSector();
    }
    langUp.inWeb = langUp.inOled = false;
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    langUp.failed = true;
  }
}

static void ICACHE_FLASH_ATTR handlePostLangDone() {
  if (langUp.failed || (!langUp.webWritten && !langUp.oledWritten)) {
    langUpCleanup();
    server.send(400, CT_TEXT, F("Ошибка загрузки пакета"));
    return;
  }
  if (!langUp.sectorBuf) langUp.sectorBuf = static_cast<uint8_t*>(malloc(LANG_SECTOR_SIZE));
  if (!langUp.sectorBuf) { langUpCleanup(); server.send(500, CT_TEXT, F("Нет памяти")); return; }
  uint32_t h = 2166136261UL;
  if (langUp.oledWritten && langUp.oledTemp) h = fnvUpdate(h, langUp.oledTemp, langUp.oledWritten);
  h = hashFlashWeb(h, langUp.webWritten);
  LangPackHeader hdr = {LANG_PACK_MAGIC, langUp.oledWritten, langUp.webWritten, h};
  memset(langUp.sectorBuf, 0xFF, LANG_SECTOR_SIZE);
  memcpy(langUp.sectorBuf, &hdr, sizeof(hdr));
  if (langUp.oledWritten && langUp.oledTemp) memcpy(langUp.sectorBuf + sizeof(hdr), langUp.oledTemp, langUp.oledWritten);
  bool ok = writeLangSector(langFlashBase() / LANG_SECTOR_SIZE, langUp.sectorBuf);
  langUpCleanup();
  if (!ok) { server.send(500, CT_TEXT, F("Ошибка Flash")); return; }
  loadLanguagePack();
  invalidateDisplay();
  server.send(200, CT_JSON, F("{\"status\":\"ok\"}"));
}

void ICACHE_FLASH_ATTR setupLanguageRoutes() {
  server.on("/api/lang", HTTP_GET, handleGetLangWeb);
  server.on("/api/lang", HTTP_POST, handlePostLangDone, handlePostLangUpload);
  server.on("/api/lang/oled", HTTP_GET, handleGetLangOled);
  server.on("/api/lang/reset", HTTP_POST, handleResetLang);
}
