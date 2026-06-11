# AIR MONITORING

Проект состоит из двух ESP32-модулей:

| Модуль | Папка | Назначение |
| --- | --- | --- |
| Сенсорный модуль | `src_sensor` | Читает BME280, MH-Z19, PMS5003/PMS3003, микрофон и отправляет JSON по BLE |
| Экранный модуль | `src_display` | Получает BLE данные, показывает их на TFT и поднимает Wi-Fi/Web UI |

## Документация

| Файл | Описание |
| --- | --- |
| [FULL_PROJECT_REPORT.md](FULL_PROJECT_REPORT.md) | Полное описание комплекса, реализации, архитектуры, BLE, веб-интерфейса, графиков и норм |
| [SENSOR_MODULE.md](SENSOR_MODULE.md) | Распиновка, датчики, JSON и прошивка сенсорного модуля |
| [DISPLAY_MODULE.md](DISPLAY_MODULE.md) | Распиновка, экраны, графики, нормы и прошивка экранного модуля |

## Основные файлы

| Файл | Назначение |
| --- | --- |
| `include/shared_config.h` | Общие пины, BLE UUID, Wi-Fi AP, период обновления |
| `include/air_packet.h` | Структура пакета воздуха и JSON сериализация |
| `src_sensor/main.cpp` | Прошивка сенсорного модуля |
| `src_display/main.cpp` | Прошивка экранного модуля |
| `src_display/web_ui.h` | Встроенный веб-интерфейс |
| `sketches/SensorModule/SensorModule.ino` | Arduino CLI обертка для сенсора |
| `sketches/DisplayModule/DisplayModule.ino` | Arduino CLI обертка для дисплея |

## Arduino CLI

Сенсорный модуль обычно прошивается на `COM8`:

```powershell
& 'C:\Program Files\Arduino CLI\arduino-cli.exe' compile --upload -p COM8 --fqbn esp32:esp32:esp32 --libraries .\lib .\sketches\SensorModule
```

Экранный модуль обычно прошивается на `COM5`:

```powershell
& 'C:\Program Files\Arduino CLI\arduino-cli.exe' compile --upload -p COM5 --fqbn esp32:esp32:esp32 --libraries .\lib .\sketches\DisplayModule
```

## PlatformIO

```powershell
pio run -e sensor
pio run -e display
```

Arduino CLI сейчас используется как основной способ прошивки, потому что он стабильнее работает с подключенными ESP32 в этой папке.
