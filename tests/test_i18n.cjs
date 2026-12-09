// Custom offline language pack engine tests (`web/i18n.js`).
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');

const context = vm.createContext({ fetch: async () => ({ ok: false }) });
const api = vm.runInContext(fs.readFileSync('web/i18n.js', 'utf8') + '; i18n', context);

assert.equal(api.name(), 'Русский');
assert.equal(api.t('Отсутствующий ключ'), 'Отсутствующий ключ');
assert.equal(api.t('Загружено {0} мин назад', [5]), 'Загружено 5 мин назад');
assert.equal(api.t('Влажность {0}% / {1}', [60, 'OK']), 'Влажность 60% / OK');

api.install({
  name: 'English',
  web: {
    'Настройки': 'Settings',
    'Загружено {0} мин назад': 'Fetched {0} min ago'
  }
});
assert.equal(api.name(), 'English');
assert.equal(api.t('Настройки'), 'Settings');
assert.equal(api.t('Загружено {0} мин назад', [12]), 'Fetched 12 min ago');

api.install({});
assert.equal(api.name(), 'Русский');
assert.equal(api.t('Настройки'), 'Настройки');
console.log('PASS: custom language pack i18n engine (install, fallback, placeholder substitution)');
