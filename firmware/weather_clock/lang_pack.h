#pragma once
#include <Arduino.h>

enum OledStrId : uint8_t {
  OS_DAY_SUN = 0, OS_DAY_MON, OS_DAY_TUE, OS_DAY_WED, OS_DAY_THU, OS_DAY_FRI, OS_DAY_SAT,
  OS_DIR_N, OS_DIR_NE, OS_DIR_E, OS_DIR_SE, OS_DIR_S, OS_DIR_SW, OS_DIR_W, OS_DIR_NW,
  OS_UV_LOW, OS_UV_MOD, OS_UV_HIGH, OS_UV_VHIGH, OS_UV_EXT,
  OS_AQI_GOOD, OS_AQI_FAIR, OS_AQI_MOD, OS_AQI_POOR, OS_AQI_VPOOR, OS_AQI_HAZ,
  OS_MOON_NEW, OS_MOON_WAXC, OS_MOON_FQ, OS_MOON_WAXG, OS_MOON_FULL, OS_MOON_WANG, OS_MOON_LQ, OS_MOON_WANC,
  OS_SYNC_NTP, OS_NO_WIFI, OS_NO_DATA, OS_NO_READING, OS_WEATHER_NA,
  OS_SUN_NA, OS_SUN_NA_SHORT, OS_SUNRISE, OS_SUNSET, OS_DAY, OS_TO_RISE, OS_TO_SET,
  OS_H_UNIT, OS_M_UNIT, OS_UV_HDR, OS_UV_HDR_STALE, OS_NO_FORECAST, OS_TOMORROW,
  OS_OUTDOOR, OS_FEELS, OS_HUMIDITY, OS_RAIN, OS_MINMAX, OS_UV_MAX,
  OS_WIND, OS_KMH, OS_MS, OS_MPH,
  OS_PRESSURE, OS_PRESSURE_MM, OS_YEST_S, OS_TODAY_S, OS_TOM_S, OS_MMHG,
  OS_MOON_HDR, OS_AQI_HDR, OS_AQI_SHORT, OS_UGM3,
  OS_UPDATING, OS_RETRY, OS_SEC, OS_MIN, OS_CLOCK_NAME, OS_CONNECTING, OS_OK,
  OS_WIFI_RESET, OS_SETUP, OS_PASS, OS_CONNECT_WIFI, OS_PIN_HDR, OS_PIN_30S,
  OLED_STR_COUNT
};

#ifdef HOST_DISPLAY_TEST
inline const char* oledStr(OledStrId id) {
  static const char* const defaults[OLED_STR_COUNT] = {
    "Вс","Пн","Вт","Ср","Чт","Пт","Сб",
    "С","СВ","В","ЮВ","Ю","ЮЗ","З","СЗ",
    "Низкий","Умеренный","Высокий","Очень выс.","Экстрем.",
    "Хорошо","Нормально","Умеренно","Плохо","Очень плохо","Опасно",
    "Новолуние","Раст. серп","1-я четв.","Раст. луна","Полнолуние","Убыв. луна","3-я четв.","Убыв. серп",
    "Синхр. NTP...","Нет Wi-Fi","Нет данных","Нет погоды","Погода недоступна",
    "Нет данных о солнце","Нет данных","Восход","Закат","День","До восх.","До зак.",
    "ч","м","УФ макс. сегодня","УФ макс.","Нет прогноза","Завтра",
    "На улице","Ощущ.","Влажность","Дождь","Мин/макс","УФ макс.",
    "Ветер","км/ч","м/с","миль/ч",
    "Давление","Давление, мм","Вч","Сег","Зав","мм рт.ст.",
    "Фаза Луны","Воздух (AQI)","Воздух","мкг/м3",
    "Обновление","Повтор ч/з","сек","мин","Погодные часы","Соединение","Готово",
    "Сброс WiFi","Настройка","Пароль:","Подкл. к Wi-Fi","PIN обновл./сброса","Показан на 30 сек."
  };
  return id < OLED_STR_COUNT ? defaults[id] : "";
}
#else
const char* oledStr(OledStrId id);
void loadLanguagePack();
void setupLanguageRoutes();
#endif
