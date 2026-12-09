(() => {
  'use strict';
  const $ = id => document.getElementById(id);
  const t = i18n.t;
  const page = location.pathname === '/config' ? 'settings' : location.pathname === '/update' ? 'update' : 'clock';
  $(page + '-page').hidden = false;
  document.querySelector(`[data-page="${page}"]`).setAttribute('aria-current', 'page');
  const setTitle = () => { document.title = `${t(page === 'settings' ? 'Настройки' : page === 'update' ? 'Обновление' : 'Время и погода')} · ${t('Погодные часы')}`; };
  setTitle();
  if (location.pathname === '/debug') $('diagnostics').open = true;
  let state, receivedAt = 0, polling = false, busy = false, savedSettings, settingsDirty = false;
  let maintenanceAction = '';
  let releaseCatalog, selectedRelease = null, releaseChecked = false, checkingRelease = false;
  const settingsForm = $('settings-form');
  const screenNames = ['Время', 'Погода', 'Восход / закат', 'Комфорт на улице', 'Вероятность дождя', 'Прогноз по дням', 'Ветер', 'Внешняя карточка', 'Дневной пик УФ', 'Давление', 'Фаза Луны', 'Качество воздуха'];
  const durationKeys = ['clock', 'weather', 'sun', 'comfort', 'rain', 'daily', 'wind', 'uv', 'pressure', 'moon', 'aqi'];
  durationKeys.forEach((key, index) => {
    const row = document.createElement('div'); row.className = 'form-row';
    const label = document.createElement('label'); label.htmlFor = 'duration-' + key;
    label.textContent = {uv: 'Дневной пик УФ', pressure: 'Давление', moon: 'Фаза Луны', aqi: 'Качество воздуха'}[key] || screenNames[index];
    const input = document.createElement('input'); input.id = label.htmlFor; input.name = 'screen_' + key + '_sec';
    input.type = 'number'; input.min = 0; input.max = 120; input.value = 0; input.required = true;
    row.append(label, input); $('screen-durations').append(row);
  });
  function message(element, text, error = false) {
    element.textContent = text;
    element.classList.toggle('error', error);
  }
  async function request(path, options = {}, timeoutMs = 12000) {
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), timeoutMs);
    try {
      const response = await fetch(path, {...options, signal: controller.signal, cache: 'no-store'});
      const text = await response.text();
      let data;
      try { data = JSON.parse(text); } catch { data = null; }
      if (!response.ok) throw new Error(data?.error || text || `Ошибка запроса (${response.status}).`);
      return data;
    } catch (error) {
      if (error.name === 'AbortError') throw new Error('Часы слишком долго не отвечают. Попробуйте снова.', {cause: error});
      if (error instanceof TypeError) throw new Error('Нет связи с часами. Проверьте питание и подключение Wi-Fi.', {cause: error});
      throw error;
    } finally { clearTimeout(timeout); }
  }
  const connectionText = () => `${t('Подключено')} · ${state.wifi.ip}`;
  const pad = n => String(n).padStart(2, '0');
  const degrees = value => state?.units?.temperature ? value * 1.8 + 32 : value;
  const degreeUnit = () => state?.units?.temperature ? '°F' : '°C';
  function forecastDate(epoch) {
    let offset = state.time.timezone_offset ?? state.time.offset;
    if (state.time.dst_enabled) {
      const year = new Date(epoch * 1000).getUTCFullYear();
      const boundary = month => Date.UTC(year, month, 31 - new Date(Date.UTC(year, month, 31)).getUTCDay(), 1) / 1000;
      if (epoch >= boundary(2) && epoch < boundary(9)) offset += 3600;
    }
    return new Date((epoch + offset) * 1000);
  }
  const uvLevels = ['Низкий', 'Умеренный', 'Высокий', 'Очень высокий', 'Экстремальный'];
  const aqiLevels = ['Хорошо', 'Нормально', 'Умеренно', 'Плохо', 'Очень плохо', 'Опасно'];
  const moonNames = ['Новолуние', 'Растущий серп', 'Первая четверть', 'Растущая луна', 'Полнолуние', 'Убывающая луна', 'Последняя четверть', 'Убывающий серп'];
  const dirNames = ['С', 'СВ', 'В', 'ЮВ', 'Ю', 'ЮЗ', 'З', 'СЗ'];
  const windUnits = ['км/ч', 'м/с', 'миль/ч'];
  const condNames = ['Ясно', 'Преимущественно ясно', 'Переменная облачность', 'Пасмурно', 'Туман', 'Морось', 'Дождь', 'Снег', 'Гроза'];
  function renderUV() {
    const target = $('uv-summary'), weather = state.weather;
    const dayNumber = epoch => Math.floor(forecastDate(epoch).getTime() / 86400000);
    const today = dayNumber(state.time.epoch);
    const uv = ahead => (state.forecast?.days || []).find(day => day.epoch && dayNumber(day.epoch) === today + ahead)?.uv;
    const format = value => Number.isFinite(value) && value >= 0 ? String(Math.round(value)) : '—';
    const value = uv(0), rounded = Math.round(value);
    const level = t(uvLevels[rounded < 3 ? 0 : rounded < 6 ? 1 : rounded < 8 ? 2 : rounded < 11 ? 3 : 4]);
    target.textContent = weather.enabled && weather.valid && state.time.ntp_synced
      ? `${t('Дневной пик УФ')} · ${t('сегодня')} ${format(value)}${format(value) === '—' ? '' : ' · ' + level} · ${t('завтра')} ${format(uv(1))}${weather.stale ? ' · ' + t('Сохранённый прогноз') : ''}`
      : t('Дневной пик УФ · ожидание прогноза и синхронизации времени');
    const mmHg = v => Number.isFinite(v) && v > 0 ? Math.round(v * 0.750062) : null;
    const pDay = ahead => (state.forecast?.days || []).find(day => day.epoch && dayNumber(day.epoch) === today + ahead);
    const vals = [-1, 0, 1].map(offset => {
      const d = pDay(offset);
      return offset === 0 && Number.isFinite(weather.pressure) && weather.pressure > 0 ? weather.pressure : (d && d.pressure > 0 ? d.pressure : null);
    });
    const mm = vals.map(mmHg);
    const pText = $('pressure-summary'), svg = $('pressure-chart');
    if (weather.enabled && weather.valid && mm.some(v => v !== null)) {
      pText.textContent = `${t('Давление')} · ${t('вчера')} ${mm[0] ?? '—'} · ${t('сегодня')} ${mm[1] ?? '—'} · ${t('завтра')} ${mm[2] ?? '—'} ${t('мм рт. ст.')}`;
      const valid = vals.filter(v => v !== null);
      let lo = Math.min(...valid), hi = Math.max(...valid);
      if (hi - lo < 8) { const mid = (lo + hi) / 2; lo = mid - 4; hi = mid + 4; }
      const xs = [10, 42, 74];
      const pts = vals.map((v, i) => v === null ? null : [xs[i], Math.round(18 - (v - lo) / (hi - lo) * 14)]);
      const ns = 'http://www.w3.org/2000/svg';
      svg.replaceChildren();
      const poly = document.createElementNS(ns, 'polyline');
      poly.setAttribute('fill', 'none'); poly.setAttribute('stroke', 'currentColor'); poly.setAttribute('stroke-width', '2');
      poly.setAttribute('points', pts.filter(Boolean).map(p => p.join(',')).join(' '));
      svg.append(poly);
      pts.forEach((p, i) => {
        if (!p) return;
        const c = document.createElementNS(ns, 'circle');
        c.setAttribute('cx', p[0]); c.setAttribute('cy', p[1]); c.setAttribute('r', i === 1 ? '3.2' : '2.2');
        c.setAttribute('fill', 'currentColor'); svg.append(c);
      });
      svg.hidden = false;
    } else {
      pText.textContent = t('Давление · ожидание данных');
      svg.hidden = true;
    }
    const parts = [];
    if (weather.enabled && Number.isFinite(weather.aqi) && weather.aqi >= 0) {
      const aqi = Math.round(weather.aqi);
      const thr = weather.aqi_us ? [51, 101, 151, 201, 301] : [20, 40, 60, 80, 100];
      const lvl = t(aqiLevels[thr.filter(v => aqi >= v).length]);
      const pm25 = Number.isFinite(weather.pm25) && weather.pm25 >= 0 ? Math.round(weather.pm25) : null;
      const pm10 = Number.isFinite(weather.pm10) && weather.pm10 >= 0 ? Math.round(weather.pm10) : null;
      parts.push(weather.aqi_us
        ? `${t('Воздух')}: US AQI ${aqi} (${lvl})${pm25 !== null ? ` · PM2.5 ~${pm25} ${t('мкг/м³')}` : ''} · IQAir`
        : `${t('Воздух')}: AQI ${aqi} (${lvl}) · PM2.5 ${pm25 ?? '—'} · PM10 ${pm10 ?? '—'} ${t('мкг/м³')}`);
    }
    if (state.time.ntp_synced) {
      const age = ((state.time.epoch - 947182440) % 2551442.877 + 2551442.877) % 2551442.877;
      const ph = age / 2551442.877;
      const ill = Math.round((1 - Math.cos(ph * 6.2831853)) * 50);
      const name = t(moonNames[ph < 0.03 || ph >= 0.97 ? 0 : ph < 0.22 ? 1 : ph < 0.28 ? 2 : ph < 0.47 ? 3 : ph < 0.53 ? 4 : ph < 0.72 ? 5 : ph < 0.78 ? 6 : 7]);
      parts.push(`${t('Луна')}: ${name} (${ill}%, ${t('день')} ${Math.floor(age / 86400) + 1}/29)`);
    }
    $('aqi-moon-summary').textContent = parts.join(' · ') || t('Воздух и Луна · ожидание данных');
  }
  function renderForecast() {
    const weather = state.weather;
    renderUV();
    const details = [];
    if (weather.valid && weather.comfort_valid) details.push(`Ощущается как ${degrees(weather.feels_like).toFixed(1) + degreeUnit()}`);
    if (weather.valid && weather.humidity >= 0) details.push(`Влажность на улице ${weather.humidity}%`);
    $('weather-extra').textContent = details.join(' · ') || 'Ожидание подробных данных о погоде.';
    function row(target, values) {
      const tr = document.createElement('tr');
      values.forEach(value => { const td = document.createElement('td'); td.textContent = value; tr.append(td); });
      target.append(tr);
    }
    $('hourly-forecast').replaceChildren(); $('daily-forecast').replaceChildren();
    for (const hour of state.forecast?.hours || []) {
      if (state.time.ntp_synced && hour.epoch <= state.time.epoch) continue;
      row($('hourly-forecast'), [forecastDate(hour.epoch).toLocaleTimeString(i18n.locale(), {hour: '2-digit', minute: '2-digit', timeZone: 'UTC'}), `${degrees(hour.temperature).toFixed(0)}${degreeUnit()}`, hour.rain >= 0 ? hour.rain + '%' : '—']);
    }
    for (const day of state.forecast?.days || []) if (day.valid) {
      if (state.time.ntp_synced && forecastDate(day.epoch).toISOString().slice(0, 10) < forecastDate(state.time.epoch).toISOString().slice(0, 10)) continue;
      row($('daily-forecast'), [forecastDate(day.epoch).toLocaleDateString(i18n.locale(), {weekday: 'short', day: 'numeric', month: 'short', timeZone: 'UTC'}), `${degrees(day.low).toFixed(0)} / ${degrees(day.high).toFixed(0)}${degreeUnit()}`, day.uv >= 0 ? day.uv.toFixed(1) : '—']);
    }
    for (const id of ['hourly-forecast', 'daily-forecast']) if (!$(id).children.length) row($(id), [t('Прогноз недоступен'), '—', '—']);
    $('external-card').textContent = state.card?.active ? `${state.card.title}: ${state.card.value} ${state.card.unit} · ${t('истекает через {seconds} с', {seconds: state.card.remaining_seconds})}` : '';
  }
  function tick() {
    if (document.hidden || page !== 'clock' || !state?.time?.ntp_synced) return;
    const date = new Date((state.time.epoch + state.time.offset + (performance.now() - receivedAt) / 1000) * 1000);
    const hour = date.getUTCHours();
    $('clock-time').textContent = `${pad(state.time.hour_format_24 ? hour : hour % 12 || 12)}:${pad(date.getUTCMinutes())}`;
    $('clock-seconds').textContent = pad(date.getUTCSeconds());
    $('clock-period').textContent = state.time.hour_format_24 ? '24ч' : hour < 12 ? 'AM' : 'PM';
    $('clock-date').textContent = date.toLocaleDateString(i18n.locale(), {weekday: 'long', day: 'numeric', month: 'long', timeZone: 'UTC'});
  }
  function condition(code) {
    if (code === 0) return [condNames[0], '☀'];
    if (code === 1) return [condNames[1], '☀'];
    if (code === 2) return [condNames[2], '☁'];
    if (code === 3) return [condNames[3], '☁'];
    if ([45, 48].includes(code)) return [condNames[4], '≋'];
    if ([51, 53, 55, 56, 57].includes(code)) return [condNames[5], '☂'];
    if ([61, 63, 65, 66, 67, 80, 81, 82].includes(code)) return [condNames[6], '☂'];
    if ([71, 73, 75, 77, 85, 86].includes(code)) return [condNames[7], '❄'];
    if ([95, 96, 97, 99].includes(code)) return [condNames[8], 'ϟ'];
    return ['Погодные условия недоступны', '—'];
  }
  function renderStatus() {
    const weather = state.weather;
    $('device-name').textContent = state.wifi.hostname;
    $('firmware-version').textContent = 'v' + state.system.firmware_version;
    if (page === 'update' && !releaseChecked) {
      releaseChecked = true;
      $('release-channel').value = state.system.firmware_version.includes('-beta.') ? 'all' : 'stable';
      checkRelease();
    }
    if (page !== 'clock') return;
    $('sync-status').textContent = t(state.time.ntp_synced ? 'Время синхронизировано' : 'Ожидание времени');
    if (!state.time.ntp_synced) {
      $('clock-time').textContent = '--:--'; $('clock-seconds').textContent = '--';
      $('clock-date').textContent = t('Ожидание синхронизации'); $('clock-period').textContent = '';
    }
    $('weather-city').textContent = weather.city || t('Ваш город');
    const valid = weather.enabled && weather.valid;
    const [description, symbol] = condition(weather.code);
    $('weather-temp').textContent = valid ? degrees(Number(weather.temperature)).toFixed(1) : '—';
    $('weather-unit').textContent = degreeUnit();
    $('weather-description').textContent = t(!weather.enabled ? 'Погода отключена' : valid ? description : 'Ожидание погоды');
    $('weather-symbol').textContent = valid ? weather.is_day === false && weather.code <= 2 ? '☾' : symbol : '—';
    $('weather-freshness').textContent = valid ? `${weather.stale ? t('Сохранённые данные') + ' · ' : ''}${t('Получено {minutes} мин назад · данным {age} мин', {minutes: Math.floor(weather.age_seconds / 60), age: Math.floor((weather.source_age_seconds ?? weather.age_seconds) / 60)})}` : '';
    const windUnit = state.units?.wind || 0;
    const wind = weather.windspeed * [1, 1 / 3.6, 0.621371][windUnit];
    const direction = weather.wind_direction >= 0 ? t(dirNames[Math.floor((weather.wind_direction + 22) / 45) % 8]) + ' ' : '';
    $('weather-wind').textContent = valid ? `${direction}${Math.round(wind)} ${t(windUnits[windUnit])}` : '—';
    $('sunrise').textContent = weather.sunrise; $('sunset').textContent = weather.sunset;
    $('display-note').textContent = t(state.display.night_active ? state.display.night_dim ? 'Ночной режим: яркость приглушена.' : 'Ночной режим: дисплей выключен. Показ PIN временно включает его.' : 'Дисплей активен');
    $('active-screen').value = state.display.screen ?? 0;
    [...$('active-screen').options].forEach(option => { option.disabled = state.display.available ? !state.display.available[option.value] : Number(option.value) > 2; });
    $('screen-hold').textContent = t(state.display.paused ? 'Возобновить смену' : 'Удержать');
    renderForecast();
    $('device-ip').textContent = state.wifi.ip;
    $('device-rssi').textContent = state.wifi.rssi + ' дБм';
    $('device-uptime').textContent = `${Math.floor(state.system.uptime / 3600)} ч ${Math.floor(state.system.uptime / 60) % 60} мин`;
    $('device-memory').textContent = (state.system.free_heap / 1024).toFixed(1) + ' КБ';
    tick();
  }
  async function refresh() {
    if (polling || busy || document.hidden) return;
    polling = true; $('refresh').disabled = true;
    try {
      state = await request('/api/status'); receivedAt = performance.now();
      renderStatus();
      message($('connection'), connectionText());
    } catch (error) { message($('connection'), error.message, true); }
    finally { polling = false; $('refresh').disabled = false; }
  }
  $('refresh').addEventListener('click', refresh);
  if (page === 'clock') {
    setInterval(tick, 1000);
    setInterval(refresh, 60000);
  }
  document.addEventListener('visibilitychange', () => {
    if (!document.hidden) { tick(); if (!state || performance.now() - receivedAt >= 60000) refresh(); }
  });
  i18n.load().then(() => {
    setTitle();
    if ($('lang-name')) $('lang-name').textContent = i18n.name();
    refresh();
  });

  async function displayControl(action, screen) {
    try {
      await request('/api/display', {method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify({action, screen})});
      message($('screen-result'), action === 'show' ? 'Экран выбран и зафиксирован.' : 'Дисплей обновлён.'); await refresh();
    } catch (error) { message($('screen-result'), error.message, true); }
  }
  $('active-screen').addEventListener('change', event => displayControl('show', Number(event.target.value)));
  $('screen-next').addEventListener('click', () => displayControl('next'));
  $('screen-hold').addEventListener('click', () => displayControl(state?.display?.paused ? 'resume' : 'hold'));
  $('download-diagnostics').addEventListener('click', () => {
    if (!state) return;
    const report = {firmware: state.system.firmware_version, uptime: state.system.uptime,
      free_heap: state.system.free_heap, max_free_block: state.system.max_free_block,
      heap_fragmentation: state.system.heap_fragmentation, ntp_synced: state.time.ntp_synced,
      wifi_rssi: state.wifi.rssi, weather_valid: state.weather.valid, weather_stale: state.weather.stale,
      weather_age_seconds: state.weather.age_seconds, source_age_seconds: state.weather.source_age_seconds,
      display: state.display};
    const url = URL.createObjectURL(new Blob([JSON.stringify(report, null, 2)], {type: 'application/json'}));
    const link = document.createElement('a'); link.href = url; link.download = 'clock-diagnostics.json'; link.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  });

  const formControl = name => settingsForm.elements.namedItem(name);
  function settingsChanges() {
    const values = {};
    if (!savedSettings) return values;
    for (const [key, old] of Object.entries(savedSettings)) {
      const input = formControl(key);
      if (!input) continue;
      const value = input.type === 'checkbox' ? input.checked : typeof old === 'number' ? Number(input.value) : typeof old === 'boolean' ? input.value === 'true' : input.value;
      if (value !== old) values[key] = value;
    }
    for (const edge of ['start', 'end']) {
      const [hour, minute] = formControl('night_' + edge).value.split(':').map(Number);
      for (const [part, value] of [['hour', hour], ['minute', minute]]) {
        const key = 'night_' + edge + '_' + part;
        if (value !== savedSettings[key]) values[key] = value;
      }
    }
    if (formControl('password').value) values.password = formControl('password').value;
    if (formControl('clear_password').checked) values.clear_password = true;
    return values;
  }
  function settingsState(showMessage = false) {
    const cityBytes = new TextEncoder().encode(formControl('city_name').value).length;
    $('city-bytes').textContent = cityBytes;
    formControl('city_name').setCustomValidity(cityBytes > 31 ? 'Сократите название города: максимум 31 байт UTF-8. Кириллица занимает по 2 байта на букву.' : '');
    settingsDirty = Object.keys(settingsChanges()).length > 0;
    $('save-settings').disabled = $('discard-settings').disabled = !settingsDirty || busy;
    document.querySelector('.save-bar').classList.toggle('dirty', settingsDirty);
    if (showMessage) message($('settings-result'), settingsDirty ? 'Есть несохранённые изменения.' : 'Нет несохранённых изменений.');
  }
  async function fillSettings(config) {
    savedSettings = config;
    $('screen-preset').value = 'custom';
    for (const [key, value] of Object.entries(config)) {
      const input = formControl(key);
      if (!input) continue;
      if (input.type === 'checkbox') input.checked = !!value;
      else input.value = String(value);
    }
    for (const edge of ['start', 'end']) formControl('night_' + edge).value = `${pad(config['night_' + edge + '_hour'])}:${pad(config['night_' + edge + '_minute'])}`;
    formControl('password').value = ''; formControl('clear_password').checked = false;
    $('brightness-value').textContent = config.brightness + ' / 7';
    $('settings-fields').disabled = busy;
    settingsState(true);
  }
  if (page === 'settings') {
    for (let offset = -43200; offset <= 50400; offset += 900) {
      const minutes = Math.abs(offset / 60);
      $('timezone').add(new Option(`UTC${offset < 0 ? '−' : '+'}${pad(Math.floor(minutes / 60))}:${pad(minutes % 60)}`, String(offset)));
    }
    request('/api/config').then(config => {
      if (![...$('timezone').options].some(option => Number(option.value) === config.timezone_offset)) $('timezone').add(new Option(`Смещение UTC ${config.timezone_offset} с`, config.timezone_offset));
      return fillSettings(config);
    }).catch(error => message($('settings-result'), error.message + ' Обновите страницу, чтобы повторить.', true));
  }
  formControl('brightness').addEventListener('input', event => { $('brightness-value').textContent = event.target.value + ' / 7'; });
  settingsForm.addEventListener('input', event => {
    if (/^(show_|screen_|clock_weather$)/.test(event.target.name)) $('screen-preset').value = 'custom';
    settingsState(true);
  });
  settingsForm.addEventListener('change', () => settingsState(true));
  settingsForm.addEventListener('invalid', event => { const details = event.target.closest('details'); if (details) details.open = true; }, true);
  $('discard-settings').addEventListener('click', () => { if (savedSettings && !busy) fillSettings(savedSettings); });
  function stageSettings(values) {
    const original = savedSettings;
    const password = formControl('password').value, clear = formControl('clear_password').checked;
    fillSettings({...original, ...values}); savedSettings = original;
    formControl('password').value = password; formControl('clear_password').checked = clear; settingsState(true);
  }
  $('screen-preset').addEventListener('change', event => {
    if (!savedSettings || event.target.value === 'custom') return;
    const preset = event.target.value;
    const detailed = preset === 'weather';
    const values = {show_weather: detailed, show_sunrise_sunset: detailed, clock_weather: event.target.value !== 'clock',
      show_comfort: detailed, show_rain: detailed, show_daily: detailed, show_wind: detailed, show_uv: preset !== 'clock',
      show_pressure: detailed, show_moon: detailed, show_aqi: detailed};
    durationKeys.forEach(key => { values['screen_' + key + '_sec'] = key === 'clock' ? 20 : 5; });
    stageSettings({...settingsChanges(), ...values});
    $('screen-preset').value = preset;
  });
  let importedSettings;
  $('import-settings').addEventListener('click', () => { if (savedSettings && !busy) $('import-file').click(); });
  $('import-file').addEventListener('change', async () => {
    const file = $('import-file').files[0];
    if (!file || !savedSettings || busy) return;
    try {
      if (file.size > 8192) throw new Error('Файл настроек должен быть не более 8 КБ.');
      const values = JSON.parse(await file.text());
      if (!values || Array.isArray(values) || typeof values !== 'object') throw new Error('Выберите JSON-объект с настройками.');
      importedSettings = {};
      for (const [key, value] of Object.entries(values)) {
        if (key === 'firmware_version' || !Object.hasOwn(savedSettings, key)) continue;
        if (typeof value !== typeof savedSettings[key] || (typeof value === 'number' && !Number.isFinite(value))) throw new Error(`Неверный тип для ${key}`);
        if (value !== savedSettings[key]) importedSettings[key] = value;
      }
      $('import-preview').textContent = Object.entries(importedSettings).map(([key, value]) => `${key}: ${JSON.stringify(savedSettings[key])} → ${JSON.stringify(value)}`).join('\n') || 'Нет изменений.';
      $('apply-import').disabled = !Object.keys(importedSettings).length; $('import-dialog').showModal();
    } catch (error) { message($('settings-result'), error.message, true); }
    finally { $('import-file').value = ''; }
  });
  $('cancel-import').addEventListener('click', () => $('import-dialog').close());
  $('apply-import').addEventListener('click', () => {
    stageSettings({...settingsChanges(), ...importedSettings}); $('import-dialog').close();
    message($('settings-result'), 'Импортировано в форму. Проверьте и сохраните для применения.');
  });
  $('city-search').addEventListener('click', async () => {
    const query = $('city-query').value.trim();
    if (query.length < 2 || busy) { message($('city-search-result'), 'Введите минимум два символа.', true); return; }
    $('city-search').disabled = true; $('city-results').replaceChildren();
    try {
      const data = await request('https://geocoding-api.open-meteo.com/v1/search?count=5&language=' + i18n.code() + '&name=' + encodeURIComponent(query));
      for (const city of data.results || []) {
        if (!Number.isFinite(city.latitude) || !Number.isFinite(city.longitude) || typeof city.name !== 'string') continue;
        const button = document.createElement('button'); button.type = 'button'; button.className = 'secondary';
        button.textContent = [city.name, city.admin1, city.country].filter(Boolean).join(', ');
        button.addEventListener('click', () => {
          const fits = new TextEncoder().encode(city.name).length <= 31;
          formControl('latitude').value = city.latitude; formControl('longitude').value = city.longitude;
          formControl('city_name').value = fits ? city.name : '';
          settingsState(true); message($('city-search-result'), `${button.textContent}. Координаты выбраны.${fits ? '' : ' Введите короткое название города.'} Проверьте часовой пояс UTC перед сохранением.`);
        });
        $('city-results').append(button);
      }
      message($('city-search-result'), $('city-results').children.length ? 'Выберите город; изменения сохраняются кнопкой «Сохранить настройки».' : 'Ничего не найдено. Попробуйте «Город, страна».');
    } catch { message($('city-search-result'), 'Поиск города недоступен. Введите координаты вручную или повторите позже.', true); }
    finally { $('city-search').disabled = false; }
  });
  settingsForm.addEventListener('submit', async event => {
    event.preventDefault();
    if (!savedSettings || busy || !settingsForm.reportValidity()) return;
    const values = settingsChanges();
    if (!Object.keys(values).length) return;
    busy = true; $('settings-fields').disabled = true; settingsState();
    message($('settings-result'), 'Сохранение…');
    try {
      const result = await request('/api/config', {method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify(values)});
      delete values.password; delete values.clear_password;
      let actual = {...savedSettings, ...values};
      if (!result.restart) {
        try { actual = await request('/api/config'); }
        catch { throw Error('Не удалось проверить сохранённые настройки. Обновите страницу.'); }
        if (Object.entries(values).some(([key, value]) =>
          key === 'latitude' || key === 'longitude' ? !Number.isFinite(actual[key]) || Math.abs(actual[key] - value) > 0.00001 : actual[key] !== value))
          throw Error('Часть настроек не сохранилась. Правки остались в форме; нажмите «Сохранить» ещё раз.');
      }
      await fillSettings(actual);
      message($('settings-result'), result.restart ? 'Сохранено. Часы перезагружаются; подключитесь с новыми параметрами сети.' : 'Сохранено.');
    } catch (error) { message($('settings-result'), error.message + (values.password ? ' Введите пароль Wi-Fi снова перед повтором.' : ''), true); }
    finally { busy = false; formControl('password').value = ''; $('settings-fields').disabled = false; settingsState(); }
  });

  document.querySelectorAll('[data-show-pin]').forEach(button => button.addEventListener('click', async () => {
    button.disabled = true;
    const result = button.parentElement.querySelector('.pin-result');
    try {
      await request('/maintenance/pin', {method: 'POST'});
      message(result, 'Прочитайте PIN на экране часов. Он отображается 30 секунд.');
    } catch (error) { message(result, error.message, true); }
    finally { button.disabled = false; }
  }));
  const pinHeader = input => ({Authorization: 'Bearer ' + input.value.replace('-', '')});
  const validPIN = input => /^[0-9]{3}-?[0-9]{3}$/.test(input.value);
  const onlineUpdate = () => $('update-source').value === 'github';
  function validateUpdate() {
    if (!onlineUpdate()) return validateFile();
    $('firmware-file').setCustomValidity('');
    const ready = selectedRelease && (!$('release-confirm').required || $('release-confirm').checked);
    $('upload-button').disabled = !ready || busy || checkingRelease;
    return !!ready && !checkingRelease;
  }
  function chooseRelease() {
    const item = releaseCatalog?.releases.find(r => r.version === $('release-version').value);
    selectedRelease = null;
    $('release-confirm').checked = false; $('release-confirm').required = false;
    $('release-confirm-row').hidden = true; $('release-notes').hidden = !item;
    message($('release-impact'), '');
    if (item) {
      const change = releases.transition(item, state.system.firmware_version);
      if (change.allowed) selectedRelease = item;
      $('release-notes').href = releases.notes(item);
      message($('release-result'), `${change.action} · v${item.version} · ${item.published.slice(0, 10)} · ${(item.size / 1024).toFixed(1)} КБ`);
      message($('release-impact'), change.notes.join(' '), !change.allowed || change.confirm);
      $('release-confirm-row').hidden = !change.confirm; $('release-confirm').required = change.confirm;
      $('upload-button').textContent = `Установить v${item.version}`;
    } else {
      message($('release-result'), 'В этом фильтре нет релизов.');
      $('upload-button').textContent = 'Установить и перезагрузить';
    }
    validateUpdate();
  }
  function filterReleases() {
    const channel = $('release-channel').value, select = $('release-version');
    select.replaceChildren();
    const items = (releaseCatalog?.releases || []).filter(r => channel === 'all' || r.version.includes('-') === (channel === 'beta')).sort((a, b) => releases.compare(b.version, a.version));
    const recommended = Object.values(releaseCatalog?.recommended || {});
    for (const item of items) {
      const option = document.createElement('option'); option.value = item.version;
      const allowed = releases.transition(item, state.system.firmware_version).allowed;
      option.textContent = `v${item.version}${item.version === state.system.firmware_version ? ' · Текущая' : ''}${recommended.includes(item.version) ? ' · Рекомендуемая' : ''}${allowed ? '' : ' · Недоступно'}`;
      select.append(option);
    }
    select.disabled = !items.length;
    select.value = (items.find(r => recommended.includes(r.version) && releases.transition(r, state.system.firmware_version).allowed) || items[0])?.version || '';
    chooseRelease();
  }
  async function checkRelease() {
    if (busy || checkingRelease) return;
    selectedRelease = null; releaseCatalog = null; checkingRelease = true;
    $('check-release').disabled = $('release-channel').disabled = $('release-version').disabled = true;
    $('release-confirm').required = false; $('release-confirm-row').hidden = true;
    $('release-version').replaceChildren(); $('release-notes').hidden = true;
    message($('release-impact'), ''); message($('catalog-date'), ''); validateUpdate();
    message($('release-result'), 'Проверка GitHub…');
    try {
      if (!state) throw Error('Подключитесь к часам перед проверкой обновлений.');
      releaseCatalog = await releases.check();
      message($('catalog-date'), ` · Каталог: ${releaseCatalog.published.replace('T', ' ')}`);
      filterReleases();
    } catch (error) { message($('release-result'), error instanceof SyntaxError ? 'Некорректный каталог релизов GitHub. Повторите позже.' : error.message, true); }
    finally { checkingRelease = false; $('check-release').disabled = $('release-channel').disabled = false; validateUpdate(); }
  }
  $('check-release').addEventListener('click', checkRelease);
  $('release-channel').addEventListener('change', filterReleases);
  $('release-version').addEventListener('change', chooseRelease);
  $('release-confirm').addEventListener('change', validateUpdate);
  $('update-source').addEventListener('change', () => {
    const online = onlineUpdate();
    $('release-options').hidden = !online; $('local-options').hidden = online;
    $('firmware-file').required = !online;
    $('release-confirm').required = online && !$('release-confirm-row').hidden;
    $('upload-button').textContent = online && selectedRelease ? `Установить v${selectedRelease.version}` : 'Загрузить и перезагрузить';
    message($('upload-result'), online ? 'Выберите релиз, затем введите PIN.' : 'Выберите непустой файл для продолжения.');
    validateUpdate();
  });
  function validateFile() {
    const file = $('firmware-file').files[0];
    const error = !file ? 'Выберите непустой файл для продолжения.' : !file.size ? 'Этот файл пустой. Выберите другой файл.' : !/\.bin(\.gz)?$/i.test(file.name) ? 'Выберите файл .bin или .bin.gz.' : '';
    $('firmware-file').setCustomValidity(error);
    $('upload-button').disabled = !!error || busy || checkingRelease;
    message($('file-info'), file ? `${file.name} · ${(file.size / 1024).toFixed(1)} КБ` : 'Файл не выбран.');
    message($('upload-result'), error || 'Готово к установке после ввода PIN.', !!file && !!error);
    return !error && !checkingRelease;
  }
  $('firmware-file').addEventListener('change', validateFile);
  function upload(file, headers, type) {
    return new Promise((resolve, reject) => {
      const xhr = new XMLHttpRequest();
      xhr.open('POST', '/update'); xhr.timeout = 180000;
      xhr.setRequestHeader('Authorization', headers.Authorization);
      xhr.upload.onprogress = event => {
        if (event.lengthComputable) {
          const percent = Math.floor(event.loaded / event.total * 100);
          $('upload-progress').value = percent;
          message($('upload-result'), percent < 100 ? `Загрузка… ${percent}%` : 'Файл отправлен. Ожидание проверки часами…');
        }
      };
      xhr.onerror = xhr.ontimeout = () => reject(new Error('Соединение потеряно. Результат обновления неизвестен. Проверьте часы перед повтором.'));
      xhr.onabort = () => reject(new Error('Загрузка отменена. Проверьте часы перед повтором.'));
      xhr.onload = () => {
        if (xhr.status === 200 && xhr.responseText.includes('Update Success!')) resolve();
        else {
          const error = xhr.responseText.startsWith('Update error:') ? xhr.responseText : xhr.status === 401 ? 'Неверный PIN. Покажите PIN на часах и повторите.' : `Часы отклонили загрузку (${xhr.status}).`;
          reject(new Error(error));
        }
      };
      const form = new FormData(); form.append(type, file);
      xhr.send(form);
    });
  }
  $('update-form').addEventListener('submit', async event => {
    event.preventDefault();
    if (busy || !validateUpdate() || !validPIN($('update-pin')) || !$('update-form').reportValidity()) return;
    const headers = pinHeader($('update-pin'));
    const item = selectedRelease, online = onlineUpdate();
    let file = $('firmware-file').files[0];
    const type = online ? 'firmware' : $('image-type').value;
    busy = true; $('upload-button').disabled = true; $('firmware-file').disabled = true;
    $('update-source').disabled = $('release-channel').disabled = $('release-version').disabled = $('check-release').disabled = $('release-confirm').disabled = true;
    $('image-type').disabled = true; $('update-pin').disabled = true;
    $('update-form').querySelector('[data-show-pin]').disabled = true;
    let accepted = false;
    try {
      message($('upload-result'), 'Проверка PIN…');
      await request('/api/maintenance/verify', {method: 'POST', headers});
      if (online) {
        message($('upload-result'), 'Загрузка с GitHub и проверка SHA-256… Не закрывайте страницу.');
        file = await releases.download(item);
      }
      $('upload-progress').hidden = false; $('upload-progress').value = 0;
      const before = await request('/api/status'), started = performance.now();
      await upload(file, headers, type); accepted = true;
      $('update-pin').value = '';
      message($('upload-result'), 'Файл принят. Ожидание перезагрузки и проверка версии…');
      let observed;
      for (let attempt = 0; attempt < 20; attempt++) {
        await new Promise(resolve => setTimeout(resolve, attempt < 5 ? 2000 : 3000));
        try { observed = await request('/api/status', {}, 3000); } catch { continue; }
        const system = observed?.system;
        const restarted = system && Number.isFinite(system.uptime) && Number.isFinite(before?.system?.uptime) && system.uptime + 2 < before.system.uptime + (performance.now() - started) / 1000;
        if (restarted && typeof system.firmware_version === 'string' && (!online || system.firmware_version === item.version)) {
          $('firmware-version').textContent = 'v' + system.firmware_version;
          message($('upload-result'), `Обновление завершено. Часы перезагружены с v${system.firmware_version}.${online ? '' : ' Версия локального файла не сверялась с релизом.'} Обновите страницу перед следующим обновлением.`);
          return;
        }
      }
      throw Error('Файл принят, но перезагрузку или версию не удалось подтвердить.' + (observed?.system?.firmware_version ? ` Последняя версия: v${observed.system.firmware_version}.` : '') + ' Проверьте часы перед повтором.');
    } catch (error) { message($('upload-result'), error.message, true); }
    finally {
      busy = false; $('update-pin').value = ''; $('update-pin').disabled = false;
      $('firmware-file').disabled = false; $('image-type').disabled = false;
      $('update-source').disabled = $('release-channel').disabled = $('release-version').disabled = $('check-release').disabled = $('release-confirm').disabled = accepted;
      $('update-form').querySelector('[data-show-pin]').disabled = false;
      $('upload-button').disabled = accepted || (online && !selectedRelease);
    }
  });
  addEventListener('beforeunload', event => { if (busy || settingsDirty) { event.preventDefault(); event.returnValue = ''; } });

  document.querySelectorAll('[data-maintenance]').forEach(button => button.addEventListener('click', () => {
    maintenanceAction = button.dataset.maintenance;
    const reset = maintenanceAction === 'eeprom-clear';
    $('maintenance-title').textContent = reset ? 'Сбросить все настройки?' : 'Перезагрузить часы?';
    $('maintenance-description').textContent = reset ? 'Будут удалены настройки Wi-Fi, дисплея и времени, а также создан новый PIN. Часы потребуется настроить заново.' : 'Часы перезагрузятся с сохранением всех настроек.';
    $('confirm-maintenance').textContent = reset ? 'Подтвердить сброс' : 'Подтвердить перезагрузку';
    $('maintenance-pin').value = ''; message($('dialog-result'), '');
    $('pin-dialog').showModal();
  }));
  $('cancel-maintenance').addEventListener('click', () => { $('maintenance-pin').value = ''; $('pin-dialog').close(); });
  $('pin-dialog').addEventListener('close', () => { $('maintenance-pin').value = ''; });
  $('maintenance-form').addEventListener('submit', async event => {
    event.preventDefault();
    if (busy || !validPIN($('maintenance-pin'))) return;
    busy = true; $('confirm-maintenance').disabled = true;
    try {
      await request('/api/' + maintenanceAction, {method: 'POST', headers: pinHeader($('maintenance-pin'))});
      $('pin-dialog').close();
      message($('maintenance-result'), maintenanceAction === 'eeprom-clear' ? 'Настройки сброшены. Подключитесь к TJ56654-Setup для повторной настройки.' : 'Перезагрузка. Ваши настройки сохранены.');
    } catch (error) { message($('dialog-result'), error.message, true); }
    finally { busy = false; $('confirm-maintenance').disabled = false; $('maintenance-pin').value = ''; }
  });
  for (const action of ['display', 'ntp']) $('test-' + action).addEventListener('click', async () => {
    try {
      await request('/test-' + action);
      message($('diagnostic-result'), action === 'display' ? 'На часах на 3 секунды показано 8888.' : 'Запрошена синхронизация времени.');
    } catch (error) { message($('diagnostic-result'), error.message, true); }
  });
  $('diagnostics').addEventListener('toggle', async () => {
    if (!$('diagnostics').open) return;
    try {
      const debug = await request('/api/debug');
      $('ntp-details').textContent = `${debug.ntp_successes} успешно / ${debug.ntp_attempts} попыток`;
      $('network-details').textContent = `${debug.gateway} / ${debug.dns}`;
      $('last-error').textContent = debug.last_error || 'Нет';
    } catch (error) { message($('diagnostic-result'), error.message, true); }
  });
  $('scan-i2c').addEventListener('click', async () => {
    try {
      const result = await request('/api/i2c-scan');
      message($('diagnostic-result'), `Устройства I²C: ${result.i2c_scan.devices.map(device => device.address).join(', ') || 'не найдено'}`);
    } catch (error) { message($('diagnostic-result'), error.message, true); }
  });
  if ($('lang-template')) {
    const dynKeys = [...condNames, ...uvLevels, ...aqiLevels, ...moonNames, ...dirNames, ...windUnits,
      'Время и погода', 'Погодные часы', 'Подключено', 'Время синхронизировано', 'Погода отключена',
      'вчера', 'сегодня', 'завтра', 'день', 'мм рт. ст.', 'мкг/м³', 'Воздух', 'Луна', 'Возобновить смену',
      'Прогноз недоступен', 'Сохранённые данные', 'Сохранённый прогноз',
      'Получено {minutes} мин назад · данным {age} мин', 'истекает через {seconds} с'];
    $('lang-template').addEventListener('click', async () => {
      try {
        const oled = await request('/api/lang/oled');
        const web = {};
        for (const k of [...new Set([...i18n.collect(), ...dynKeys])].sort()) web[k] = t(k);
        const pack = {name: i18n.name(), code: i18n.code(), locale: i18n.locale(), oled, web};
        const url = URL.createObjectURL(new Blob([JSON.stringify(pack, null, 2)], {type: 'application/json'}));
        const a = document.createElement('a'); a.href = url; a.download = 'weather-clock-lang.json'; a.click();
        setTimeout(() => URL.revokeObjectURL(url), 1000);
        message($('lang-result'), 'Шаблон скачан.');
      } catch (e) { message($('lang-result'), e.message, true); }
    });
    $('lang-upload').addEventListener('click', () => { if (!busy) $('lang-file').click(); });
    $('lang-file').addEventListener('change', async () => {
      const file = $('lang-file').files[0];
      if (!file || busy) return;
      try {
        const data = JSON.parse(await file.text());
        if (!data || typeof data !== 'object' || Array.isArray(data)) throw Error('Нужен JSON-объект перевода.');
        const form = new FormData();
        if (Array.isArray(data.oled) && data.oled.length) {
          const packed = new TextEncoder().encode(data.oled.map(s => String(s ?? '').replace(/\0/g, '')).join('\0') + '\0');
          if (packed.length > 1536) throw Error('Строки OLED превышают 1536 байт UTF-8.');
          form.append('oled', new Blob([packed]), 'oled.bin');
        }
        const webPack = {name: String(data.name || 'Свой язык'), code: String(data.code || 'ru'), locale: String(data.locale || 'ru-RU'), web: data.web && typeof data.web === 'object' ? data.web : {}};
        const webBytes = new TextEncoder().encode(JSON.stringify(webPack));
        if (webBytes.length > 24576) throw Error('Словарь web превышает 24 КБ.');
        form.append('web', new Blob([webBytes], {type: 'application/json'}), 'web.json');
        message($('lang-result'), 'Загрузка перевода…');
        await request('/api/lang', {method: 'POST', body: form});
        i18n.install(webPack);
        setTitle();
        $('lang-name').textContent = i18n.name();
        message($('lang-result'), 'Перевод загружен и применён (веб + OLED).');
      } catch (e) { message($('lang-result'), e.message, true); }
      finally { $('lang-file').value = ''; }
    });
    $('lang-reset').addEventListener('click', async () => {
      try {
        await request('/api/lang/reset', {method: 'POST'});
        i18n.install({});
        setTitle();
        $('lang-name').textContent = i18n.name();
        message($('lang-result'), 'Сброшено на русский язык.');
      } catch (e) { message($('lang-result'), e.message, true); }
    });
  }
  addEventListener('pagehide', () => { $('update-pin').value = ''; $('maintenance-pin').value = ''; });
})();
