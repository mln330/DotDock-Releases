#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${IDF_PATH:?Activate ESP-IDF v6.0.3 export.sh first}"
idf.py --version | grep -F v6.0.3
cd "$ROOT/firmware"
if [ ! -f components/gen_bmgr_codes/board_manager.defaults ]; then
  idf.py set-target esp32s3
  idf.py bmgr -c ../boards -b lcdwiki_es3c35p
fi
mkdir -p build-dotdock
idf.py -B build-dotdock -D SDKCONFIG=build-dotdock/sdkconfig -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;components/gen_bmgr_codes/board_manager.defaults' -DWISP_BOARD=lcdwiki_es3c35p reconfigure
cmake --build build-dotdock --parallel "${DOTDOCK_BUILD_JOBS:-2}"
cd build-dotdock
python -m esptool --chip esp32s3 merge-bin --pad-to-size 16MB -o dotdock-es3c35p-experimental-merged.bin @flash_args
sha256sum dotdock-es3c35p-experimental-merged.bin > dotdock-es3c35p-experimental-merged.bin.sha256
