#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
root="$PWD"
inc=(-I"$root/tests" -I"$root/firmware/managed_components/bblanchon__arduinojson/src")
for comp in wisp_base wisp_core wisp_hal wisp_net wisp_os wisp_port_sim; do inc+=(-I"$root/components/$comp/include"); done
out="$(mktemp /tmp/dd-owner-wifi-service.XXXXXX)"
trap 'rm -f "$out"' EXIT
g++ -std=c++20 -O1 -pthread "${inc[@]}" dotdock/hardware-qa/owner-wifi-service-fixture.cpp components/wisp_net/src/wifi_service.cpp components/wisp_core/src/{storage_manager,device_registry,event_bus,log,latest_save}.cpp components/wisp_port_sim/os/os_sim.cpp components/wisp_base/src/{error,value,json,sha256}.cpp components/wisp_os/src/flash_guard.cpp components/wisp_hal/src/{device,display_geometry}.cpp -o "$out"
"$out"
