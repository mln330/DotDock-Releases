#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -f "$out/test" "$out/http.o" "$out/peer.o" "$out/worker.mjs"; rmdir "$out"' EXIT
cc -std=gnu17 -c dotdock/event-gateway/esp32-sender/http_bounds.c -o "$out/http.o"
cc -std=gnu17 -c dotdock/event-gateway/esp32-sender/pinned_peer.c -o "$out/peer.o"
c++ -std=c++20 -I dotdock/device-mailbox -I dotdock/event-gateway/esp32-sender -I components/wisp_base/include -I firmware/managed_components/bblanchon__arduinojson/src dotdock/device-mailbox/native-event-job.cpp dotdock/device-mailbox/native-event-job-fixture.cpp components/wisp_base/src/value.cpp components/wisp_base/src/json.cpp components/wisp_base/src/error.cpp "$out/http.o" "$out/peer.o" -lcrypto -o "$out/test"
node dotdock/device-mailbox/native-event-job-node-fixture.mjs "$out/test"

node dotdock/device-mailbox/site/build-single-site.mjs "$out/worker.mjs"
DD_BUNDLED_WORKER="file://$out/worker.mjs" DD_NATIVE_JOB_FIXTURE="$out/test" node dotdock/device-mailbox/site/paired-mailbox-fixture.mjs
