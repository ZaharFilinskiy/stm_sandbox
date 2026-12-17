#!/bin/bash
set -eu
cd "$(dirname "$0")"
a=${ASCON_DIR:-../../lwdep/src/individual/ASCON}
c=${CIFRA_DIR:-../../cfdep/src}
cc=${CC:-arm-linux-gnueabihf-gcc}
mkdir -p out
flags=(-O2 -Wall -pthread -static -s -I../Core/crypto bench.c ../Core/crypto/protocol.c)
"$cc" "${flags[@]}" -I"$a" "$a"/{ascon128,internal-ascon,aead-common}.c "$a/internal-ascon-arm-cm3.S" -Wl,-z,noexecstack -o out/ascon
"$cc" "${flags[@]}" -DCCM_BENCH -I"$c" -I"$c/ext" "$c"/{aes,ccm,cbcmac,modes,blockwise,gf128}.c -o out/ccm
"$cc" -O2 -static -s timer.c -o out/timer
"$cc" -DPROFILE "${flags[@]}" -I"$a" "$a"/{ascon128,internal-ascon,aead-common}.c "$a/internal-ascon-arm-cm3.S" -Wl,-z,noexecstack -o out/traceascon
"$cc" -DPROFILE "${flags[@]}" -DCCM_BENCH -I"$c" -I"$c/ext" "$c"/{aes,ccm,cbcmac,modes,blockwise,gf128}.c -o out/traceccm

"$cc" "${flags[@]/bench.c/nettimer.c}" -I"$a" "$a"/{ascon128,internal-ascon,aead-common}.c "$a/internal-ascon-arm-cm3.S" -Wl,-z,noexecstack -o out/nettimer
