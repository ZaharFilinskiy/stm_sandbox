#!/bin/bash
set -eu
cd "$(dirname "$0")"
a=../../../crypto_lib/lightweight-crypto/lightweight-crypto/src/individual/ASCON
c=../../../crypto_lib/cifra/cifra/src
t=$(mktemp -d)
common=(-std=gnu11 -O2 -I../../Core/crypto test_protocol.c ../../Core/crypto/protocol.c)
gcc "${common[@]}" -I"$a" "$a"/{ascon128,internal-ascon,aead-common}.c -o "$t/ascon"
"$t/ascon" >"$t/packets"
python3 test_decoder.py "$t/packets"
gcc "${common[@]}" -DCCM_BENCH -I"$c" -I"$c/ext" "$c"/{aes,ccm,cbcmac,modes,blockwise,gf128}.c -o "$t/ccm"
"$t/ccm" >/dev/null
echo 'PASS AES-CCM'
