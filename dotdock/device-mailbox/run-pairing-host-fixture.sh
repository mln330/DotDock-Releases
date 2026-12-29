#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
out=$(mktemp -d)
trap 'rm -f "$out/test"; rmdir "$out"' EXIT
c++ -std=c++20 -I dotdock/device-mailbox/test-stubs -I components/wisp_base/include \
 -I firmware/managed_components/bblanchon__arduinojson/src \
 dotdock/device-mailbox/native-pairing-client-fixture.cpp dotdock/device-mailbox/native-pairing-client.cpp \
 components/wisp_base/src/value.cpp components/wisp_base/src/json.cpp components/wisp_base/src/error.cpp -lcrypto -o "$out/test"
"$out/test"
