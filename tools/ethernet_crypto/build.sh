#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
make -j8 CONFIG=ethernet_crypto CAPTURE=1 BUILD=build/ec-test
make -j8 CONFIG=ethernet_crypto CAPTURE=1 CCM=1 BUILD=build/ec-ccm
make -j8 CONFIG=ethernet_crypto
make -j8 BUILD=build/legacy-check
