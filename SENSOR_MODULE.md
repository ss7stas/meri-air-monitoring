# Сенсорный модуль

Сенсорный ESP32 собирает данные с датчиков воздуха и отправляет JSON строкой по BLE characteristic на модуль с экраном.

## Назначение

| Узел | Что делает |
| --- | --- |
| ESP32 | Читает датчики, собирает JSON, поднимает BLE server |
| BME280 | Температура, влажность, давление |
| MH-Z19 | CO2 |
| PMS5003 / PMS3003 | PM1, PM2.5, PM10 |
| Микрофон | Условный уровень шума |
| BLE | Передача данных на дисплей |

## Распиновка

| Датчик | Пин датчика | ESP32 |
| --- | --- | --- |
| BME280 | VCC | 3.3V |
| BME280 | GND | GND |
| BME280 | SDA | GPIO21 |
| BME280 | SCL | GPIO22 |
| MH-Z19 | VCC | 5V |
| MH-Z19 | GND | GND |
| MH-Z19 | TX | GPIO16 |
| MH-Z19 | RX | GPIO17 |
| PMS5003 / PMS3003 | VCC | 5V |
| PMS5003 / PMS3003 | GND | GND |
| PMS5003 / PMS3003 | TX | GPIO32 |
| PMS5003 / PMS3003 | RX | GPIO33 |
| Микрофон | VCC | 3.3V |
| Микрофон | GND | GND |
| Микрофон | DO / OUT | GPIO23 |

Для PMS достаточно `VCC`, `GND`, `TX`, `RX`. `SET` и `RESET` можно не подключать, главное не сажать их на GND. Если `SET` сидит на GND, датчик уходит в сон.

Если у микрофона используется аналоговый выход `AO`, лучше перенести его на ADC-пин ESP32, например `GPIO34`, и поменять `MIC_PIN` в `include/shared_config.h`.

## BLE

| Параметр | Значение |
| --- | --- |
| BLE name | `AIR_SENSOR_01` |
| Service UUID | `12345678-1234-1234-1234-1234567890ab` |
| Characteristic UUID | `abcd1234-5678-90ab-cdef-1234567890ab` |
| Characteristic | `READ` + `NOTIFY` |
| Период отправки | 2000 мс |

## JSON пакет

Пример строки, которую сенсор отправляет по BLE и печатает в Serial Monitor:

```json
{
  "device": "air_sensor_01",
  "uptime": 120,
  "temp": 28.4,
  "hum": 35.2,
  "pressure": 696.1,
  "co2": 850,
  "pm1": 2,
  "pm25": 5,
  "pm10": 8,
  "noise": 25,
  "status": "normal",
  "sensors": {
    "climate": true,
    "co2": true,
    "pm": true,
    "mic": true
  },
  "co2_warming": false
}
```

## Файлы прошивки

| Файл | Назначение |
| --- | --- |
| `src_sensor/main.cpp` | Основная прошивка сенсорного модуля |
| `include/shared_config.h` | Пины, BLE UUID, период обновления |
| `include/air_packet.h` | Структура данных, JSON, статус воздуха |
| `sketches/SensorModule/SensorModule.ino` | Обертка для Arduino CLI |

## Прошивка через Arduino CLI

Сенсорный модуль сейчас подключался как `COM8`.

```powershell
& 'C:\Program Files\Arduino CLI\arduino-cli.exe' compile --upload -p COM8 --fqbn esp32:esp32:esp32 --libraries .\lib .\sketches\SensorModule
```

## Проверка Serial Monitor

Скорость порта: `115200`.

После старта в мониторе должны идти только JSON строки примерно раз в 2 секунды. Если датчик не отвечает, его значение будет `-1`, а соответствующий флаг в `sensors` будет `false`.

## Нормальная проверка железа

1. BME280: `sensors.climate=true`, есть `temp`, `hum`, `pressure`.
2. MH-Z19: `sensors.co2=true`, есть `co2`. Первую минуту `co2_warming=true`.
3. PMS5003/PMS3003: `sensors.pm=true`, есть `pm1`, `pm25`, `pm10`.
4. Микрофон на GPIO23: `sensors.mic=true`, `noise` считается по цифровым переключениям.
5. Дисплей должен находить BLE устройство `AIR_SENSOR_01`.
