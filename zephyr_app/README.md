# Измерительная прошивка Zephyr для NUCLEO-H755ZI-Q

Приложение запускается на Cortex-M7 с адреса 0x08020000. Zephyr обслуживает планирование, SysTick, семафоры и блокировку Flash. Драйвер радио, настройка SPI4, сеть lwIP, камера и консоль собираются из исходников проекта. Для радиопакета требуется библиотека в соседнем каталоге ../rf24/RF24.

## Сборка

Использована ревизия Zephyr 669baaaa0 и ревизии cmsis, cmsis_6, hal_stm32 из её west.yml. Перед сборкой активируйте Python-окружение с west и зависимостями Zephyr. Потребуются CMake, Ninja, make и arm-none-eabi-gcc/g++. CMake Zephyr требует каталог исходников без пробелов. В этом рабочем пространстве исходники доступны через отдельное дерево Git той же ревизии.

Из корня stm_zephyr выполните:

```bash
export ZEPHYR_BASE=/tmp/lat-kernel
export ZEPHYR_TOOLCHAIN_VARIANT=cross-compile
export CROSS_COMPILE=/usr/bin/arm-none-eabi-
mods="$(realpath '../zephyr os/modules/hal')"
cmake -GNinja -S zephyr_app -B build/zephyr \
  -DBOARD=nucleo_h755zi_q/stm32h755xx/m7 \
  "-DZEPHYR_MODULES=$mods/cmsis;$mods/cmsis_6;$mods/stm32"
cmake --build build/zephyr
```

При восстановлении окружения создайте дерево без пробелов командой
`git -C '../zephyr os/zephyr' worktree add --detach /tmp/lat-kernel 669baaaa0`.
ELF находится в build/zephyr/zephyr/zephyr.elf. Перед прошивкой проверьте, что начало векторов находится в 0x08020000.

## Измерение

После запуска сетевых сервисов TIM5 отмечает событие каждые 500 мс. Поток радио опрашивает его с паузой в один тик. Первые 40 записей дают базовую серию. Для следующих 40 сетевой поток выполняет дополнительную целочисленную работу. После 80 событий массив latency_samples остаётся в ОЗУ для чтения через SWD. Повторный сброс запускает новую серию.
