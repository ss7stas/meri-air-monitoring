# Экранный модуль

Экранный ESP32 получает JSON от сенсорного модуля по BLE, показывает данные на TFT ST7789 и поднимает Wi-Fi точку доступа с Web UI.

## Назначение

| Узел | Что делает |
| --- | --- |
| ESP32 | BLE client, Wi-Fi AP, Web UI, управление TFT |
| TFT 2.0 SPI GMT020-02-8P | Основной экран мониторинга |
| Touch TTP223 | Переключение экранов коротким касанием |
| BLE | Получение JSON от `AIR_SENSOR_01` |
| Wi-Fi AP | Доступ к веб-интерфейсу с телефона |

## Распиновка

| Узел | Пин узла | ESP32 |
| --- | --- | --- |
| TFT | VCC | 3.3V |
| TFT | GND | GND |
| TFT | SCL / SCK / CLK | GPIO18 |
| TFT | SDA / MOSI / DIN | GPIO23 |
| TFT | RES / RST | GPIO14 |
| TFT | DC / A0 | GPIO27 |
| TFT | CS | GPIO5 |
| TFT | BL / LED | GPIO13 |
| TTP223 | VCC | 3.3V |
| TTP223 | GND | GND |
| TTP223 | I/O / SIG | GPIO25 |

`BL / LED` подключен к GPIO13 и включается на старте. Режим сна по долгому удержанию удален.

## Управление

| Действие | Результат |
| --- | --- |
| Короткое касание TTP223 | Следующий экран |
| Долгое удержание | Не используется |

## Экраны

| N | Экран | Содержимое |
| --- | --- | --- |
| 0 | Главный | CO2, температура, влажность, PM2.5, отметки `НОРМА` / `ВЫШЕ НОРМЫ` / `ВНЕ НОРМЫ` |
| 1 | Частицы | PM1, PM2.5, PM10, давление, шум |
| 2 | График CO2 | Последняя минута CO2 |
| 3 | График климат | Последняя минута температуры и влажности |
| 4 | График частиц | Последняя минута PM1, PM2.5, PM10 |
| 5 | График среды | Последняя минута давления и шума |
| 6 | QR Wi-Fi | QR для подключения к Wi-Fi `AIR_MONITORING` |
| 7 | QR Web | QR для открытия `http://192.168.4.1` |

На QR-экранах QR-код автоматически увеличивается на 3 секунды и возвращается обратно.

## Шкалы графиков

Все графики используют историю примерно за 60 секунд. Ось X: слева `60s`, справа `now`.

| Экран | Ось Y |
| --- | --- |
| CO2 | `400-2000 ppm` |
| Температура / влажность | `T 0-40 C`, `H 0-100%` |
| Частицы | `0-100 ug/m3` |
| Давление / шум | `680-780 mmHg`, `20-100 dB` |

## Нормы для главного экрана

| Показатель | Норма в прошивке | Отображение при превышении |
| --- | --- | --- |
| Температура | `20-23 C` | `ВНЕ НОРМЫ` ниже диапазона, `ВЫШЕ НОРМЫ` выше диапазона |
| Влажность | `30-60%` | `ВНЕ НОРМЫ` ниже диапазона, `ВЫШЕ НОРМЫ` выше диапазона |
| CO2 | `<= 1000 ppm` | `ВЫШЕ НОРМЫ` |
| PM2.5 | `<= 15 ug/m3` | `ВЫШЕ НОРМЫ` |

Для температуры и влажности использован ориентир CDC/AIA для operating/surgical rooms: `20-23 C`, `30-60% RH`. Для PM2.5 использован ориентир WHO 2021: `15 ug/m3` как 24-часовой уровень. Для CO2 отдельный найденный лимит для операционных не применялся; `1000 ppm` используется как практический индикатор вентиляции.

## BLE

| Параметр | Значение |
| --- | --- |
| Sensor BLE name | `AIR_SENSOR_01` |
| Display BLE name | `AIR_DISPLAY_01` |
| Service UUID | `12345678-1234-1234-1234-1234567890ab` |
| Characteristic UUID | `abcd1234-5678-90ab-cdef-1234567890ab` |
| Characteristic | `READ` + `NOTIFY` |
| Нет связи | если данные старше 7000 мс |

## Wi-Fi и Web UI

| Параметр | Значение |
| --- | --- |
| SSID | `AIR_MONITORING` |
| Password | `12345678` |
| IP | `192.168.4.1` |
| mDNS | `air-monitoring.local` |

URL:

```text
http://192.168.4.1
http://air-monitoring.local
http://192.168.4.1/api/state
http://192.168.4.1/api/status
```

## Файлы прошивки

| Файл | Назначение |
| --- | --- |
| `src_display/main.cpp` | Основная прошивка экранного модуля |
| `src_display/web_ui.h` | Встроенный HTML/CSS/JS веб-интерфейс |
| `src_display/kstu_logo.h` | Битовая карта логотипа |
| `include/shared_config.h` | Пины, BLE UUID, Wi-Fi AP |
| `include/air_packet.h` | JSON структура данных |
| `sketches/DisplayModule/DisplayModule.ino` | Обертка для Arduino CLI |

## Прошивка через Arduino CLI

Экранный модуль обычно подключается как `COM5`.

```powershell
& 'C:\Program Files\Arduino CLI\arduino-cli.exe' compile --upload -p COM5 --fqbn esp32:esp32:esp32 --libraries .\lib .\sketches\DisplayModule
```

## Проверка

1. После старта должен появиться 5-секундный экран загрузки с логотипом.
2. Дисплей ищет BLE `AIR_SENSOR_01`.
3. При получении данных главный экран обновляет только значения и подписи нормы.
4. Короткое касание переключает 8 экранов по кругу.
5. Телефон подключается к Wi-Fi `AIR_MONITORING`, веб-интерфейс открывается по `http://192.168.4.1`.

## Источники по нормам

- CDC, Appendix B. Air, ventilation requirements for operating/surgical rooms: https://www.cdc.gov/infection-control/hcp/environmental-control/appendix-b-air.html
- WHO Global Air Quality Guidelines: https://www.who.int/news-room/questions-and-answers/item/who-global-air-quality-guidelines
