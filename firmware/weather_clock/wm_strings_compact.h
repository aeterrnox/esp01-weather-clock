#pragma once
// Русская локализация и компактные стили captive-портала WiFiManager 2.0.17.
// Все маршруты, формы, скрипты и токены сохранены без изменений.
#include <wm_consts_en.h>

const char WM_LANGUAGE[] PROGMEM = "ru-RU";

const char HTTP_HEAD_START[] PROGMEM =
  "<!DOCTYPE html><html lang='ru'><head><meta charset='UTF-8'>"
  "<meta name='viewport' content='width=device-width,initial-scale=1,user-scalable=no'/>"
  "<title>{v}</title>";

const char HTTP_SCRIPT[] PROGMEM =
  "<script>function c(l){"
  "document.getElementById('s').value=l.getAttribute('data-ssid')||l.innerText||l.textContent;"
  "p=l.nextElementSibling.classList.contains('l');document.getElementById('p').disabled=!p;"
  "if(p)document.getElementById('p').focus();}"
  "function f(){var x=document.getElementById('p');x.type=x.type==='password'?'text':'password';}</script>";

const char HTTP_HEAD_END[] PROGMEM = "</head><body class='{c}'><div class='wrap'>";
const char HTTP_ROOT_MAIN[] PROGMEM = "<h1>{t}</h1><h3>{v}</h3>";

const char * const HTTP_PORTAL_MENU[] PROGMEM = {
  "<form action='/wifi' method='get'><button>Настроить Wi-Fi</button></form><br/>\n",
  "<form action='/0wifi' method='get'><button>Wi-Fi (без скана)</button></form><br/>\n",
  "<form action='/info' method='get'><button>Инфо</button></form><br/>\n",
  "<form action='/param' method='get'><button>Параметры</button></form><br/>\n",
  "<form action='/close' method='get'><button>Закрыть</button></form><br/>\n",
  "<form action='/restart' method='get'><button>Перезагрузка</button></form><br/>\n",
  "<form action='/exit' method='get'><button>Выход</button></form><br/>\n",
  "<form action='/erase' method='get'><button class='D'>Сброс</button></form><br/>\n",
  "<form action='/update' method='get'><button>Обновление</button></form><br/>\n",
  "<hr><br/>"
};

const char HTTP_PORTAL_OPTIONS[] PROGMEM = "";
const char HTTP_ITEM_QI[] PROGMEM = "<div role='img' aria-label='{r}%' title='{r}%' class='q q-{q} {i} {h}'></div>";
const char HTTP_ITEM_QP[] PROGMEM = "<div class='q {h}'>{r}%</div>";
const char HTTP_ITEM[] PROGMEM = "<div><a href='#p' onclick='c(this)' data-ssid='{V}'>{v}</a>{qi}{qp}</div>";

const char HTTP_FORM_START[] PROGMEM = "<form method='POST' action='{v}'>";
const char HTTP_FORM_WIFI[] PROGMEM =
  "<label for='s'>Сеть Wi-Fi</label><input id='s' name='s' maxlength='32' autocorrect='off' autocapitalize='none' placeholder='{v}'><br/>"
  "<label for='p'>Пароль</label><input id='p' name='p' maxlength='64' type='password' placeholder='{p}'>"
  "<input type='checkbox' id='showpass' onclick='f()'> <label for='showpass'>Показать пароль</label><br/>";
const char HTTP_FORM_WIFI_END[] PROGMEM = "";
const char HTTP_FORM_STATIC_HEAD[] PROGMEM = "<hr><br/>";
const char HTTP_FORM_END[] PROGMEM = "<br/><button type='submit'>Сохранить</button></form>";
const char HTTP_FORM_LABEL[] PROGMEM = "<label for='{i}'>{t}</label>";
const char HTTP_FORM_PARAM_HEAD[] PROGMEM = "<hr><br/>";
const char HTTP_FORM_PARAM[] PROGMEM = "<br/><input id='{i}' name='{n}' maxlength='{l}' value='{v}' {c}>\n";

const char HTTP_SCAN_LINK[] PROGMEM = "<br/><form action='/wifi?refresh=1' method='POST'><button name='refresh' value='1'>Обновить</button></form>";
const char HTTP_SAVED[] PROGMEM = "<div class='msg'>Сохранено.<br/>Подключение к сети…</div>";
const char HTTP_PARAMSAVED[] PROGMEM = "<div class='msg S'>Сохранено</div>";
const char HTTP_END[] PROGMEM = "</div></body></html>";
const char HTTP_ERASEBTN[] PROGMEM = "<br/><form action='/erase' method='get'><button class='D'>Сбросить Wi-Fi</button></form>";
const char HTTP_UPDATEBTN[] PROGMEM = "<br/><form action='/update' method='get'><button>Обновление</button></form>";
const char HTTP_BACKBTN[] PROGMEM = "<hr><form action='/' method='get'><button>Назад</button></form>";

const char HTTP_STATUS_ON[] PROGMEM = "<div class='msg S'><strong>Подключено</strong>: {v}<br/><small>IP: {i}</small></div>";
const char HTTP_STATUS_OFF[] PROGMEM = "<div class='msg {c}'><strong>Нет связи</strong>: {v}{r}</div>";
const char HTTP_STATUS_OFFPW[] PROGMEM = "<br/>Неверный пароль";
const char HTTP_STATUS_OFFNOAP[] PROGMEM = "<br/>Сеть не найдена";
const char HTTP_STATUS_OFFFAIL[] PROGMEM = "<br/>Ошибка подключения";
const char HTTP_STATUS_NONE[] PROGMEM = "<div class='msg'>Сеть не задана</div>";
const char HTTP_BR[] PROGMEM = "<br/>";

const char HTTP_STYLE[] PROGMEM =
  "<style>body{font:16px system-ui,sans-serif;text-align:center;color:#1f3544;background:#f3f5f7}"
  ".wrap{display:inline-block;text-align:left;width:100%;max-width:500px;overflow-wrap:anywhere}*{box-sizing:border-box}"
  "input,select,button{font:inherit;max-width:100%;padding:8px;margin:5px 0;min-height:44px;width:100%}"
  "input[type=checkbox],input[type=radio]{width:auto;min-height:0}"
  "button{background:#1e6085;color:#fff;border:0;border-radius:4px;cursor:pointer}a{color:#1e6085}"
  ".msg{border-left:3px solid;padding:12px;margin:12px 0}.D{color:#a22}.S{color:#275}.h{display:none}"
  "dt{font-weight:bold}dd{margin:0 0 8px}td{vertical-align:top}:disabled{opacity:.5}"
  ".q{float:right}.q.l:before{content:'* ';font-size:12px}.q-0:after{content:'0/4'}"
  ".q-1:after{content:'1/4'}.q-2:after{content:'2/4'}.q-3:after{content:'3/4'}.q-4:after{content:'4/4'}"
  ":focus-visible{outline:2px solid #1e6085;outline-offset:2px}</style>";

const char HTTP_HELP[] PROGMEM = "";
const char HTTP_UPDATE[] PROGMEM = "Прошивка<br/><form method='POST' action='u' enctype='multipart/form-data' onchange=\"document.getElementById('uploadbin').style.display=this.value==''?'none':'initial'\"><input type='file' name='update' accept='.bin'><button id='uploadbin' type='submit' class='h D'>Обновить</button></form>";
const char HTTP_UPDATE_FAIL[] PROGMEM = "<div class='msg D'><strong>Ошибка обновления</strong></div>";
const char HTTP_UPDATE_SUCCESS[] PROGMEM = "<div class='msg S'><strong>Готово.</strong> Перезагрузка…</div>";

const char HTTP_INFO_esphead[] PROGMEM = "<h3>ESP8266</h3><hr><dl>";
const char HTTP_INFO_fchipid[] PROGMEM = "<dt>Flash ID</dt><dd>{1}</dd>";
const char HTTP_INFO_corever[] PROGMEM = "<dt>Ядро</dt><dd>{1}</dd>";
const char HTTP_INFO_bootver[] PROGMEM = "<dt>Загрузчик</dt><dd>{1}</dd>";
const char HTTP_INFO_lastreset[] PROGMEM = "<dt>Сброс</dt><dd>{1}</dd>";
const char HTTP_INFO_flashsize[] PROGMEM = "<dt>Flash</dt><dd>{1} Б</dd>";
const char HTTP_INFO_memsmeter[] PROGMEM = "<br/><progress value='{1}' max='{2}'></progress></dd>";
const char HTTP_INFO_memsketch[] PROGMEM = "<dt>Скетч</dt><dd>{1}/{2} Б";
const char HTTP_INFO_freeheap[] PROGMEM = "<dt>ОЗУ</dt><dd>{1} Б</dd>";
const char HTTP_INFO_wifihead[] PROGMEM = "<br/><h3>Wi-Fi</h3><hr>";
const char HTTP_INFO_uptime[] PROGMEM = "<dt>Работа</dt><dd>{1}м {2}с</dd>";
const char HTTP_INFO_chipid[] PROGMEM = "<dt>Chip ID</dt><dd>{1}</dd>";
const char HTTP_INFO_idesize[] PROGMEM = "<dt>Flash IDE</dt><dd>{1} Б</dd>";
const char HTTP_INFO_sdkver[] PROGMEM = "<dt>SDK</dt><dd>{1}</dd>";
const char HTTP_INFO_cpufreq[] PROGMEM = "<dt>CPU</dt><dd>{1}МГц</dd>";
const char HTTP_INFO_apip[] PROGMEM = "<dt>IP AP</dt><dd>{1}</dd>";
const char HTTP_INFO_apmac[] PROGMEM = "<dt>MAC AP</dt><dd>{1}</dd>";
const char HTTP_INFO_apssid[] PROGMEM = "<dt>SSID AP</dt><dd>{1}</dd>";
const char HTTP_INFO_apbssid[] PROGMEM = "<dt>BSSID</dt><dd>{1}</dd>";
const char HTTP_INFO_stassid[] PROGMEM = "<dt>SSID</dt><dd>{1}</dd>";
const char HTTP_INFO_staip[] PROGMEM = "<dt>IP</dt><dd>{1}</dd>";
const char HTTP_INFO_stagw[] PROGMEM = "<dt>Шлюз</dt><dd>{1}</dd>";
const char HTTP_INFO_stasub[] PROGMEM = "<dt>Маска</dt><dd>{1}</dd>";
const char HTTP_INFO_dnss[] PROGMEM = "<dt>DNS</dt><dd>{1}</dd>";
const char HTTP_INFO_host[] PROGMEM = "<dt>Хост</dt><dd>{1}</dd>";
const char HTTP_INFO_stamac[] PROGMEM = "<dt>MAC</dt><dd>{1}</dd>";
const char HTTP_INFO_conx[] PROGMEM = "<dt>Связь</dt><dd>{1}</dd>";
const char HTTP_INFO_autoconx[] PROGMEM = "<dt>Авто</dt><dd>{1}</dd>";
const char HTTP_INFO_aboutver[] PROGMEM = "<dt>WiFiManager</dt><dd>{1}</dd>";
const char HTTP_INFO_aboutarduino[] PROGMEM = "<dt>Arduino</dt><dd>{1}</dd>";
const char HTTP_INFO_aboutsdk[] PROGMEM = "<dt>SDK</dt><dd>{1}</dd>";
const char HTTP_INFO_aboutdate[] PROGMEM = "<dt>Сборка</dt><dd>{1}</dd>";

const char S_brand[] PROGMEM = "Погодные часы";
const char S_debugPrefix[] PROGMEM = "*wm:";
const char S_y[] PROGMEM = "Да";
const char S_n[] PROGMEM = "Нет";
const char S_enable[] PROGMEM = "Вкл";
const char S_disable[] PROGMEM = "Выкл";
const char S_GET[] PROGMEM = "GET";
const char S_POST[] PROGMEM = "POST";
const char S_NA[] PROGMEM = "—";
const char S_passph[] PROGMEM = "********";
const char S_titlewifisaved[] PROGMEM = "Сохранено";
const char S_titlewifisettings[] PROGMEM = "Сохранено";
const char S_titlewifi[] PROGMEM = "Настройка Wi-Fi";
const char S_titleinfo[] PROGMEM = "Инфо";
const char S_titleparam[] PROGMEM = "Параметры";
const char S_titleparamsaved[] PROGMEM = "Сохранено";
const char S_titleexit[] PROGMEM = "Выход";
const char S_titlereset[] PROGMEM = "Сброс";
const char S_titleerase[] PROGMEM = "Очистка";
const char S_titleclose[] PROGMEM = "Закрыть";
const char S_options[] PROGMEM = "опции";
const char S_nonetworks[] PROGMEM = "Сети не найдены.";
const char S_staticip[] PROGMEM = "IP";
const char S_staticgw[] PROGMEM = "Шлюз";
const char S_staticdns[] PROGMEM = "DNS";
const char S_subnet[] PROGMEM = "Маска";
const char S_exiting[] PROGMEM = "Выход";
const char S_resetting[] PROGMEM = "Перезагрузка…";
const char S_closing[] PROGMEM = "Портал продолжает работу.";
const char S_error[] PROGMEM = "Ошибка";
const char S_notfound[] PROGMEM = "Не найдено\n";
const char S_uri[] PROGMEM = "URI: ";
const char S_method[] PROGMEM = "\nМетод: ";
const char S_args[] PROGMEM = "\nАргументы: ";
const char S_parampre[] PROGMEM = "param_";
const char D_HR[] PROGMEM = "----";
const char S_ssidpre[] PROGMEM = "ESP";
