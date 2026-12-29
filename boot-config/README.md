# boot-config

Select language / Оберіть мову / Выберите язык:
- [English](#english)
- [Українська](#українська)
- [Русский](#русский)

---

## English

**boot-config** is a Device Tree and boot configuration utility
for OpenWrt on Allwinner (`sun8i-h3`, `sun50i-h5`) boards. It
supports peripheral toggling (`okay`/`disabled`), GPIO pin
remapping, DT overlays, and automatic detection/repacking of
FIT `uImage`, standalone `.dtb`, and SPI MTD partitions.

### Hardware Compatibility & Overlays
- **Sunxi Allwinner `sun8i-h3` & `sun50i-h5`:** Register addresses
  used by `boot-config` are identical across both SoCs; the only
  differences depend on specific board hardware features.
- **Overlays directory:**
  - In source tree: `boot-config/src/dt-overlays`
  - On target device: `/etc/dt-overlays` (you can add custom
    `*_overlays.dts` files here).
- **`aliases` and `moduls`:** Contain node aliases and register
  names used to bind overlays to target hardware nodes.
- **Example (enable audio codec, w1 overlay & flash):**
  ```sh
  boot-config overlays codec
  boot-config save
  boot-config overlays w1
  boot-config pack
  ```

### Key Features
- **Auto-Detection (`detect`):** Automatically locates DTB/FIT
  across `/boot/uImage`, `/boot/dtb` (`*.dtb`), dedicated SPI
  `"dtb"` MTD partitions, or SPI `"uboot"` FIT partitions.
- **Normalize DTS (`save`):** Compiles and decompiles `/tmp/t-dts`
  via a temporary DTB (`dts -> dtb -> dts`) to merge applied
  overlays and clean up structure without flashing.
- **Staged Editing in `/tmp/t-dts`:** Module toggles (`on`/`off`),
  GPIO edits, and overlays accumulate changes in `/tmp/t-dts`
  without wearing out flash on every step.
- **Single-Command Flashing (`pack` / `dts-dtb`):** Compiles
  `/tmp/t-dts` (preserving `__symbols__`), recalculates FIT
  headers, checks MTD bounds, and writes to `/boot` or SPI.
- **Multi-DTB & Overlay Support (`list` / `--node`):** Lists and
  targets specific `fdt` or `fdt-overlay` nodes inside FIT.
- **Safe Recovery (`restore`):** Restores the original image
  from `<path>.orig` (or `/tmp/mtd_*.orig` on SPI).

### Dependencies
- `dtc` (Device Tree Compiler)
- `dumpimage` (from `uboot-tools`, required for FIT containers)
- `mtd` (standard OpenWrt utility for SPI MTD flashing)

### Usage
```text
boot-config <command|module> [args] [-n|--node <name>] [--dry-run]
```

#### FIT / DTB Management Commands
- `detect`              : Auto-detect DTB/FIT medium and backup
- `list`                : List `fdt` and `fdt-overlay` nodes
- `repack` | `dtb-dts`  : Extract DTB into `/tmp/t-dts`
- `check`               : Validate `/tmp/t-dts` without writing
- `pack`   | `dts-dtb`  : Compile and flash `/tmp/t-dts`
- `restore`             : Restore original image from backup
- `-h` | `--help` | `-?`: Show full help and module list

#### Peripheral & Overlay Examples
```sh
# 1. Check detected storage medium
boot-config detect

# 2. Stage multiple changes in /tmp/t-dts (no flash writes yet)
boot-config i2c0 on
boot-config usb2 off
boot-config w1 PA10
boot-config overlays i2c4

# 3. Validate syntax and write updated FIT/DTB once
boot-config check
boot-config pack


# List all FDT and overlay nodes inside /boot/uImage
boot-config list

# Extract default (first) DTB from /boot/uImage
boot-config repack

# Extract a specific DTB or overlay node by name
boot-config repack --node fdt-2
boot-config repack --node fdt-overlay-1

# Validate syntax and FIT structure without modifying /boot/uImage
boot-config check

# Compile and write updated /boot/uImage (automatically targets the node from repack)
boot-config pack

# Work with a custom uImage path
boot-config repack /tmp/test_uImage --node fdt-1
boot-config pack /tmp/test_uImage --dry-run

# Restore original /boot/uImage from backup
boot-config restore
```

---

## Українська

**boot-config** — утиліта керування конфігурацією завантаження
та Device Tree для OpenWrt на платах Allwinner (`sun8i-h3`,
`sun50i-h5`). Підтримує вмикання/вимикання периферії (`okay` /
`disabled`), перепризначення пінів GPIO, DT-оверлеї, а також
автодетекцію та перепакування FIT `uImage`, окремих `.dtb` і
розділів SPI MTD.

### Апаратна сумісність та робота з оверлеями
- **Sunxi Allwinner `sun8i-h3` та `sun50i-h5`:** адреси регістрів
  (які використовує `boot-config`) однакові для обох чипів;
  відмінності стосуються лише особливостей конкретної плати.
- **Розташування оверлеїв:**
  - У вихідному коді: `boot-config/src/dt-overlays`
  - На роутері (Orange Pi): `/etc/dt-overlays` (сюди можна
    додавати власні файли `*_overlays.dts`).
- **Файли `aliases` та `moduls`:** містять псевдоніми та імена
  регістрів, за якими оверлеї прив'язуються до вузлів DTS.
- **Приклад (додати оверлей аудіокодека і w1 та записати):**
  ```sh
  boot-config overlays codec
  boot-config save
  boot-config overlays w1
  boot-config pack
  ```

### Основні можливості
- **Автодетекція носія (`detect`):** автоматично знаходить DTB/FIT
  у `/boot/uImage`, `/boot/dtb` (`*.dtb`), окремому розділі SPI
  `"dtb"` або FIT-контейнері на початку розділу SPI `"uboot"`.
- **Нормалізація DTS (`save`):** компілює та декомпілює
  `/tmp/t-dts` через тимчасовий DTB (`dts -> dtb -> dts`),
  об'єднуючи додані оверлеї без запису на флеш.
- **Пакетне редагування у `/tmp/t-dts`:** команди зміни модулів
  (`on`/`off`), пінів GPIO та оверлеїв накопичують зміни у
  `/tmp/t-dts` без миттєвого перезапису флеш-пам'яті.
- **Запис однією командою (`pack` / `dts-dtb`):** компілює
  `/tmp/t-dts` (зі збереженням `__symbols__`), оновлює FIT,
  перевіряє розмір розділу MTD і записує у `/boot` або SPI.
- **Мульти-DTB та оверлеї (`list` / `--node`):** перегляд і вибір
  конкретного вузла `fdt` або `fdt-overlay` усередині FIT.
- **Відновлення (`restore`):** повертає оригінальний образ із
  `<шлях>.orig` (або `/tmp/mtd_*.orig` для SPI).

### Залежності
- `dtc` (Device Tree Compiler)
- `dumpimage` (із `uboot-tools`, для роботи з FIT-образами)
- `mtd` (стандартна утиліта OpenWrt для запису у SPI MTD)

### Використання
```text
boot-config <команда|модуль> [арг] [-n|--node <ім'я>] [--dry-run]
```

#### Команди керування FIT / DTB
- `detect`              : Визначити носій DTB/FIT та шлях бекапу
- `list`                : Показати вузли `fdt` та `fdt-overlay`
- `repack` | `dtb-dts`  : Витягти DTB у `/tmp/t-dts`
- `check`               : Перевірити `/tmp/t-dts` без запису
- `pack`   | `dts-dtb`  : Скомпілювати та записати `/tmp/t-dts`
- `restore`             : Відновити оригінал із резервної копії
- `-h` | `--help` | `-?`: Показати повну довідку та список модулів

#### Приклади роботи
```sh
# 1. Перевірити визначений носій DTB/FIT
boot-config detect

# 2. Накопичити зміни в /tmp/t-dts (без запису на флеш)
boot-config i2c0 on
boot-config usb2 off
boot-config w1 PA10
boot-config overlays i2c4

# 3. Перевірити синтаксис і один раз записати FIT/DTB
boot-config check
boot-config pack

# Переглянути список усіх FDT та оверлеїв у /boot/uImage
boot-config list

# Витягти стандартний (перший) DTB із /boot/uImage
boot-config repack

# Витягти конкретний DTB або оверлей за назвою
boot-config repack --node fdt-2
boot-config repack --node fdt-overlay-1

# Перевірити синтаксис і структуру FIT без запису в /boot/uImage
boot-config check

# Скомпілювати та записати оновлений /boot/uImage
boot-config pack

# Робота з довільним шляхом до файлу uImage
boot-config repack /tmp/test_uImage --node fdt-1
boot-config pack /tmp/test_uImage --dry-run

# Відновити оригінальний /boot/uImage з резервної копії
boot-config restore
```

---

## Русский

**boot-config** — утилита управления конфигурацией загрузки
и Device Tree для OpenWrt на платах Allwinner (`sun8i-h3`,
`sun50i-h5`). Поддерживает включение/выключение периферии (`okay` /
`disabled`), переназначение пинов GPIO, DT-оверлеи, а также
автодетекцию и перепаковку FIT `uImage`, отдельных `.dtb` и
разделов SPI MTD.

### Аппаратная совместимость и работа с оверлеями
- **Sunxi Allwinner `sun8i-h3` & `sun50i-h5`:** Адреса регистров,
  используемые `boot-config`, одинаковы для обоих SoC; различия
  зависят только от аппаратных особенностей конкретной платы.
- **Каталог оверлеев:**
  - В исходном коде: `boot-config/src/dt-overlays`
  - На целевом устройстве: `/etc/dt-overlays` (сюда можно
    добавлять собственные файлы `*_overlays.dts`).
- **`aliases` и `moduls`:** Содержат псевдонимы узлов и имена
  регистров, используемые для привязки оверлеев к целевым
  аппаратным узлам.
- **Пример (включить оверлеи аудиокодека и w1 и записать):**
  ```sh
  boot-config overlays codec
  boot-config save
  boot-config overlays w1
  boot-config pack
  ```

### Основные возможности
- **Автодетекция носителя (`detect`):** автоматически находит DTB/FIT
  в `/boot/uImage`, `/boot/dtb` (`*.dtb`), выделенном разделе SPI
  `"dtb"` или FIT-контейнере в начале раздела SPI `"uboot"`.
- **Нормализация DTS (`save`):** компилирует и декомпилирует
  `/tmp/t-dts` через временный DTB (`dts -> dtb -> dts`),
  объединяя добавленные оверлеи без записи на флеш.
- **Пакетное редактирование в `/tmp/t-dts`:** команды изменения
  модулей (`on`/`off`), пинов GPIO и оверлеев накапливают правки в
  `/tmp/t-dts` без мгновенной перезаписи флеш-памяти.
- **Запись одной командой (`pack` / `dts-dtb`):** компилирует
  `/tmp/t-dts` (с сохранением `__symbols__`), обновляет FIT,
  проверяет размер раздела MTD и записывает в `/boot` или SPI.
- **Мульти-DTB и оверлеи (`list` / `--node`):** просмотр и выбор
  конкретного узла `fdt` или `fdt-overlay` внутри FIT.
- **Восстановление (`restore`):** возвращает исходный образ из
  `<путь>.orig` (или `/tmp/mtd_*.orig` для SPI).

### Зависимости
- `dtc` (Device Tree Compiler)
- `dumpimage` (из `uboot-tools`, для работы с FIT-образами)
- `mtd` (стандартная утилита OpenWrt для записи в SPI MTD)

### Использование
```text
boot-config <команда|модуль> [арг] [-n|--node <имя>] [--dry-run]
```

#### Команды управления FIT / DTB
- `detect`              : Определить носитель DTB/FIT и путь бэкапа
- `list`                : Показать узлы `fdt` и `fdt-overlay`
- `repack` | `dtb-dts`  : Извлечь DTB в `/tmp/t-dts`
- `check`               : Проверить `/tmp/t-dts` без записи
- `pack`   | `dts-dtb`  : Скомпилировать и записать `/tmp/t-dts`
- `restore`             : Восстановить оригинал из резервной копии
- `-h` | `--help` | `-?`: Показать полную справку и список модулей

#### Примеры работы
```sh
# 1. Проверить определённый носитель DTB/FIT
boot-config detect

# 2. Накопить изменения в /tmp/t-dts (без записи на флеш)
boot-config i2c0 on
boot-config usb2 off
boot-config w1 PA10
boot-config overlays i2c4

# 3. Проверить синтаксис и один раз записать FIT/DTB
boot-config check
boot-config pack

# Посмотреть список всех FDT и оверлеев в /boot/uImage
boot-config list

# Извлечь стандартный (первый) DTB из /boot/uImage
boot-config repack

# Извлечь конкретный DTB или оверлей по имени
boot-config repack --node fdt-2
boot-config repack --node fdt-overlay-1

# Проверить синтаксис и структуру FIT без записи в /boot/uImage
boot-config check

# Скомпилировать и записать обновлённый /boot/uImage
boot-config pack

# Работа с произвольным путём к файлу uImage
boot-config repack /tmp/test_uImage --node fdt-1
boot-config pack /tmp/test_uImage --dry-run

# Восстановить исходный /boot/uImage из резервной копии
boot-config restore
```
