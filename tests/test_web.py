#!/usr/bin/env python3
"""Browser regressions against the actual embedded UI, with a simulated clock API.
No device is contacted. Requires playwright==1.58.0 and its Chromium browser.
"""
import argparse
from copy import deepcopy
import gzip
from pathlib import Path
import re
from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--screenshots', type=Path)
args = parser.parse_args()
header = (root / 'firmware/weather_clock/web_assets.h').read_text(encoding='utf-8')
html = gzip.decompress(bytes(int(value, 16) for value in re.findall(r'0x([0-9a-f]{2})', header))).decode('utf-8')
version = re.search(r'FIRMWARE_VERSION "([^"]+)"', (root / 'firmware/weather_clock/config.h').read_text(encoding='utf-8')).group(1)

status = dict(
    wifi=dict(hostname='living-room-clock', ip='192.168.2.149', rssi=-58),
    time=dict(epoch=1791031680, offset=3600, ntp_synced=True, hour_format_24=True),
    system=dict(firmware_version=version, uptime=92400, free_heap=28320, language=0),
    display=dict(night_active=False, screen=0, paused=False, available=[True] * 12),
    units=dict(temperature=0, wind=0),
    weather=dict(enabled=True, valid=True, stale=False, temperature=22.4, code=1, windspeed=12.5,
                 age_seconds=180, city='Bishkek', sunrise='07:31', sunset='19:14',
                 comfort_valid=True, feels_like=21.2, humidity=68, wind_direction=270,
                 is_day=True, source_epoch=1791031500, pressure=1012.0, aqi=86, aqi_us=True,
                 aqi_stale=False, pm25=28.0, pm10=-1),
    forecast=dict(hours=[dict(epoch=1791036000, temperature=22, rain=60)],
                  days=[dict(epoch=1790985600, low=16, high=23, uv=4.2, pressure=1010, pressure_min=1008, pressure_max=1013, valid=True),
                        dict(epoch=1791072000, low=15, high=22, uv=5.8, pressure=1014, pressure_min=1012, pressure_max=1016, valid=True)])
)
config = dict(
    firmware_version=version, ssid='Home', hostname='living-room-clock', timezone_offset=21600, dst_enabled=False,
    brightness=4, ntp_server='pool.ntp.org', ntp_interval=3600, hour_format_24=True,
    latitude=42.87, longitude=74.59, city_name='Bishkek', weather_enabled=True, weather_interval=1800,
    display_rotation_sec=5, display_orientation=2, show_weather=True, show_sunrise_sunset=True,
    night_enabled=False, night_start_hour=23, night_start_minute=0, night_end_hour=7, night_end_minute=0,
    clock_weather=False, dissolve=True, temperature_unit=0, wind_unit=0, night_action=0, night_brightness=0,
    external_enabled=False, sun_countdown=False, show_comfort=False, show_rain=False, show_daily=False,
    show_wind=False, show_uv=False, show_pressure=True, show_moon=True, show_aqi=True, iqair_key=''
)
config.update({'screen_' + k + '_sec': 0 for k in ['clock', 'weather', 'sun', 'comfort', 'rain', 'daily', 'wind', 'uv', 'pressure', 'moon', 'aqi']})

lang_pack = {}
updates = []
api_status = deepcopy(status)

def route_request(route):
    request = route.request
    path = request.url.removeprefix('http://clock.test')
    if path in ('/', '/config', '/debug', '/update') and request.method == 'GET':
        route.fulfill(status=200, content_type='text/html; charset=utf-8', body=html)
    elif path == '/api/status':
        route.fulfill(json=api_status)
    elif path == '/api/debug':
        route.fulfill(json=dict(ntp_attempts=4, ntp_successes=4, gateway='192.168.2.1', dns='192.168.2.1', last_error=''))
    elif path == '/api/config':
        if request.method == 'POST':
            updates.append(request.post_data_json)
            config.update({k: v for k, v in request.post_data_json.items() if k not in ('password', 'clear_password')})
            route.fulfill(json={'status': 'ok', 'restart': False})
        else:
            route.fulfill(json=config)
    elif path == '/api/lang':
        if request.method == 'GET':
            route.fulfill(json=lang_pack)
        else:
            route.fulfill(json={'status': 'ok'})
    elif path == '/api/lang/oled':
        route.fulfill(json=['Вс', 'Пн'])
    elif path == '/api/lang/reset':
        lang_pack.clear()
        route.fulfill(json={'status': 'ok'})
    elif path == '/api/display':
        route.fulfill(json={'status': 'ok'})
    elif request.url.startswith('https://raw.githubusercontent.com/'):
        route.fulfill(status=404, body='Unavailable')
    else:
        raise AssertionError('Unexpected request: ' + path)

with sync_playwright() as p:
    browser = p.chromium.launch()
    context = browser.new_context(viewport={'width': 1280, 'height': 800}, device_scale_factor=1)
    context.route('**/*', route_request)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda error: errors.append(str(error)))

    def open_page(path):
        page.goto('http://clock.test' + path)
        page.locator('#connection').filter(has_text='192.168.2.149').wait_for()

    def no_overflow():
        assert page.evaluate('document.documentElement.scrollWidth <= window.innerWidth')

    open_page('/')
    assert page.locator('#clock-title').inner_text() == 'Состояние устройства'
    assert 'US AQI 86' in page.locator('#aqi-moon-summary').inner_text()
    no_overflow()

    open_page('/config')
    page.locator('#settings-fields:not([disabled])').wait_for()
    page.locator('#iqair-key').fill('test-iqair-key')
    page.locator('#save-settings').click()
    page.locator('#settings-result').filter(has_text='Настройки сохранены').wait_for()
    assert updates[-1].get('iqair_key') == 'test-iqair-key'

    lang_pack.update(name='English', web={'Состояние устройства': 'Device status', 'Настройки': 'Settings'})
    open_page('/')
    page.locator('#clock-title').filter(has_text='Device status').wait_for()
    assert page.locator('nav [data-page=settings]').inner_text() == 'Settings'

    lang_pack.clear()
    page.set_viewport_size({'width': 390, 'height': 844})
    for path in ('/', '/config', '/update'):
        open_page(path)
        no_overflow()

    assert not errors, errors
    browser.close()
print('PASS: Russian UI, IQAir key save, offline /api/lang translation pack, mobile/desktop layout')
