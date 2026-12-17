#!/bin/bash
set -eu
cd "$(dirname "$0")/../../.."
make -C stm_bare -j8 CONFIG=ethernet_crypto
make -C stm_bare -j8 CONFIG=ethernet_crypto CCM=1
source /tmp/zos-env/bin/activate
export ZEPHYR_BASE=/tmp/lat-kernel ZEPHYR_TOOLCHAIN_VARIANT=cross-compile CROSS_COMPILE=/usr/bin/arm-none-eabi-
mods=/tmp/lat-zws/modules/hal
cd stm_zephyr
for variant in ec ec-sv ec-ccm-sv ec-ccm; do
    trace=n
    if [[ $variant == *-sv ]]; then trace=y; fi
    cmake -GNinja -S zephyr_app -B build/$variant -DBOARD=nucleo_h755zi_q/stm32h755xx/m7 \
        "-DZEPHYR_MODULES=$mods/cmsis;$mods/cmsis_6;/tmp/lat-hal-stm32" \
        -DEC=$variant -DCONFIG_TRACING=$trace -DCONFIG_TRACING_USER=$trace
    cmake --build build/$variant -j8
done
