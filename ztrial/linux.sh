set -eu
a=../lwdep/src/individual/ASCON
arm-linux-gnueabihf-gcc -static -O2 -ICore/crypto -I$a ztrial/main.c Core/crypto/protocol.c $a/{aead-common,ascon128,internal-ascon}.c $a/internal-ascon-arm-cm3.S -Wl,-z,noexecstack -o /tmp/stub_linux
