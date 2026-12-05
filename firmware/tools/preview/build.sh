#!/bin/sh
# Builds the preview renderer. Needs Adafruit-GFX-Library and ArduinoJson checkouts:
#   GFX=/path/to/Adafruit-GFX-Library/src  AJ=/path/to/ArduinoJson/src  ./build.sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
FW="$HERE/../../cruise_board"
g++ -DARDUINO=100 -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 -DARDUINOJSON_ENABLE_PROGMEM=0 -std=c++17 -O1 -Wall -Wno-unused-function \
  -I"$HERE/stubs" -I"$FW" -I"$GFX" -I"$AJ" \
  "$HERE/preview.cpp" "$FW/dashboard_ui.cpp" "$GFX/Adafruit_GFX.cpp" -o "$HERE/preview"
echo "built $HERE/preview"
