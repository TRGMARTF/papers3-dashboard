# M5Stack Paper S3 — рабочая среда

Плата: **M5Stack Paper S3** (SKU C139)
- ESP32-S3, QFN56, rev v0.2, 240 МГц, dual core
- 8 МБ PSRAM (OPI), 16 МБ flash (quad, 3.3 V)
- Дисплей: 4.7" e-ink, 960×540, 16 градаций серого
- Тач: GT911 (ёмкостный, 2 точки)
- Батарея 1800 мАч, RTC BM8563, IMU, бузер
- USB: нативный USB-Serial/JTAG (VID 303A:PID 1001)
- MAC: `a0:85:e3:f0:ad:70`

## Что установлено

| Компонент | Версия | Путь |
|---|---|---|
| Arduino IDE | 2.3.11 | `%LOCALAPPDATA%\Programs\arduino-ide` |
| Arduino CLI | 1.6.0 | `C:\Program Files\Arduino CLI\arduino-cli.exe` |
| Ядро M5Stack | 3.3.10 | `%LOCALAPPDATA%\Arduino15\packages\m5stack\hardware\esp32\3.3.10` |
| M5Unified | 0.3.1 | `%USERPROFILE%\Documents\Arduino\libraries\M5Unified` |
| M5GFX | 0.3.1 | `%USERPROFILE%\Documents\Arduino\libraries\M5GFX` |
| esptool | 5.7.0 | `pip install --user esptool` |
| pyserial | 3.5 | `pip install --user pyserial` |

FQBN платы: `m5stack:esp32:m5stack_papers3`

## Важно: блокировка arduino.cc

`downloads.arduino.cc` и `www.arduino.cc` отдают **403 (Cloudflare)** с этого IP.
Из-за этого штатные `core install` / `lib install` / `board list` падают.

Индексы и компоненты поставлены вручную — всё работает офлайн:

- `%LOCALAPPDATA%\Arduino15\package_m5stack_index.json` — от CDN M5Stack (доступен)
- `%LOCALAPPDATA%\Arduino15\package_index.json` — минимальный, только `arduino:dfu-util`
- `%LOCALAPPDATA%\Arduino15\library_index.json` — пустой `{"libraries":[]}`
- тулчейн и `ctags`/`serial-discovery`/`mdns-discovery`/`serial-monitor` разложены по
  `%LOCALAPPDATA%\Arduino15\packages\{m5stack,builtin}\tools\...`

`arduino-cli` при каждом запуске всё равно пытается обновить индекс и печатает
ошибку 403 в stderr — **на работу это не влияет**, сборка и прошивка проходят.

### Подводный камень с ctags

Universal Ctags 6.1.0 **несовместим**: он генерирует прототипы без типа возврата
(`setup();` вместо `void setup();`), и сборка падает с
`expected constructor, destructor, or type conversion before ';' token`.

Нужен именно **Exuberant Ctags 5.8-arduino11**:
`https://github.com/arduino/ctags/releases/download/5.8-arduino11/ctags-5.8-arduino11-i686-mingw32.zip`
Он лежит в `packages\builtin\tools\ctags\6.1.0\ctags.exe` (имя папки — версия,
которую ожидает CLI, бинарник — правильный).

## Важно: сброс после прошивки

После `upload` плата на нативном USB **не стартует приложение** от RTS-сброса —
остаётся в загрузчике, serial молчит. Нужен watchdog-сброс:

```powershell
python -m esptool --port COM3 --before usb-reset --after watchdog-reset flash_id
```

Только после этого скетч запускается. В Arduino IDE это лечится нажатием
кнопки **Reset** на плате (или переподключением USB).

## Проверенные команды

```powershell
$exe = "C:\Program Files\Arduino CLI\arduino-cli.exe"
$fqbn = "m5stack:esp32:m5stack_papers3"

# компиляция
& $exe compile --fqbn $fqbn .\hello_papers3

# прошивка
& $exe upload -p COM3 --fqbn $fqbn .\hello_papers3

# запустить приложение после прошивки
python -m esptool --port COM3 --before usb-reset --after watchdog-reset flash_id

# чтение serial (pyserial, 115200)
python -c "import serial,time; s=serial.Serial('COM3',115200,timeout=0.3); time.sleep(1); print(s.read(2000))"
```

Результат сборки:


    Скетч использует 584176 байт (18%) памяти устройства.
    Глобальные переменные используют 26608 байт (8%) динамической памяти.


## Если плата «отваливается»

Наблюдалось однократное исчезновение устройства с шины. Причины по частоте:

1. **Кабель** — только data-кабель, не charge-only. Менять первым делом.
2. Порт USB на ПК напрямую, не через хаб.
3. Питание: при прошивке плата потребляет заметно больше.

Проверить, что видна:

```powershell
Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -match 'VID_303A' }
```

## Структура проекта

```
paper-s3/
  hello_papers3/      # smoke-тест: дисплей + данные чипа + heartbeat в serial
  serial_only/        # тест только Serial, без M5 (диагностика)
  build/              # артефакты: .bin, bootloader, merged (16 МБ)
```
