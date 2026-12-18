set -e
root=$(pwd)
cd ~/zbench
export PATH=$PWD/env/bin:$PATH
export ZEPHYR_BASE=$PWD/zephyr-4.2.0 ZEPHYR_TOOLCHAIN_VARIANT=cross-compile CROSS_COMPILE=/usr/bin/arm-none-eabi-

test -e cmsis || ln -s cmsis-* cmsis
cmake -DDTC_OVERLAY_FILE=$root/ztrial/app.overlay -GNinja -S $root/ztrial -B build -DBOARD=zybo -DZEPHYR_MODULES=$PWD/cmsis >$root/zt.log 2>&1
ninja -C build -j6 >>$root/zt.log 2>&1
cp build/zephyr/zephyr.elf $root/rt/zephyr.elf

