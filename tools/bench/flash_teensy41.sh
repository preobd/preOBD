#!/bin/sh
# Flash ONE Teensy 4.1 when another Teensy is attached (pio upload can't pick
# the board). Usage: tools/bench/flash_teensy41.sh <port> <firmware.hex>
# The 134-baud open sends only that port's board to HalfKay; the loader then
# programs whichever board is in HalfKay. The first write usually fails: retry.
port=$1; hex=$2
python3 -c "import serial,time; s=serial.Serial('$port',134); time.sleep(0.3); s.close()" 2>/dev/null
sleep 1
for try in 1 2 3; do
    perl -e 'alarm 40; exec @ARGV' ~/.platformio/packages/tool-teensy/teensy_loader_cli --mcu=TEENSY41 -w -v "$hex" && exit 0
    echo "loader attempt $try failed, retrying"; sleep 1
done
exit 1
