# Linux kernel module: virtual ping interface

Этот проект содержит модуль ядра Linux на C, который:

- создаёт виртуальный сетевой интерфейс `vping0`;
- создаёт файл `/proc/vping0_ipv4`;
- принимает IPv4-адрес через `procfs`;
- отвечает на `ICMP Echo Request` (`ping`), отправленные через интерфейс `vping0` на заданный адрес.

## Структура

- `vping.c` - исходный код модуля ядра.
- `CMakeLists.txt` - основной сценарий сборки и запуска теста через CMake.
- `Kbuild` - описание модуля для инфраструктуры Kbuild ядра.
- `tests/smoke_test.sh` - простой smoke-тест с загрузкой модуля и проверкой `ping`.

## Требования

- Linux с заголовками ядра для текущей версии:
  - `linux-headers-$(uname -r)`
  - `build-essential`
- утилиты `cmake`, `make`, `gcc`, `ip`, `ping`
- права `root` для загрузки/выгрузки модуля

Для Debian/Ubuntu:

```bash
sudo apt update
sudo apt install -y build-essential cmake linux-headers-$(uname -r) iproute2 iputils-ping
```

## Сборка

Из корня проекта:

```bash
cmake -S . -B build
cmake --build build
```

После успешной сборки появится файл `vping.ko`.

Важно: CMake используется как основной интерфейс сборки, а внутри вызывает штатную систему сборки модулей ядра Linux через `Kbuild`.

## Использование

### 1. Загрузить модуль

```bash
sudo insmod vping.ko
```

Проверить, что интерфейс появился:

```bash
ip link show vping0
```

### 2. Поднять интерфейс

```bash
sudo ip link set vping0 up
```

### 3. Задать IPv4 адрес через `procfs`

```bash
echo 10.200.0.1 | sudo tee /proc/vping0_ipv4
cat /proc/vping0_ipv4
```

Важно: этот адрес хранится внутри модуля и используется логикой ответа на `ping`. Он не добавляется в системную таблицу адресов через `ip addr add`.

### 4. Добавить маршрут до тестового адреса через `vping0`

```bash
sudo ip route replace 10.200.0.1/32 dev vping0
```

### 5. Проверить ответ на `ping`

```bash
ping -I vping0 10.200.0.1
```

Если всё настроено корректно, модуль сгенерирует `ICMP Echo Reply`.

## Запуск теста

```bash
cmake --build build --target test-module
```

или напрямую:

```bash
bash tests/smoke_test.sh ./vping.ko
```

Скрипт:

1. загружает модуль;
2. поднимает интерфейс;
3. записывает IP в `/proc/vping0_ipv4`;
4. добавляет маршрут `/32` через `vping0`;
5. выполняет `ping`;
6. очищает окружение после завершения.

## Выгрузка модуля

```bash
sudo rmmod vping
```

## Очистка артефактов сборки

```bash
cmake --build build --target clean-module
```

## Ограничения

- Это учебная реализация, а не полноценный драйвер.
- Модуль отвечает только на `ICMP Echo Request`.
- Проверка ориентирована на локальный сценарий с маршрутом через `vping0`.
- Поддерживается только один настраиваемый IPv4 адрес.
