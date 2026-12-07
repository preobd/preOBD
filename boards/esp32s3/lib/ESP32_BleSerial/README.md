# ESP32_BleSerial (vendored, patched)

[avinabmalla/ESP32_BleSerial](https://github.com/avinabmalla/ESP32_BleSerial)
v1.0.4, MIT (`LICENSE.txt`), used by the ESP32-S3's BLE console
(`src/transports/transport_ble_esp32.h`). It lives in the board's folder and
only `esp32s3dev` lists it (`board.ini`, `symlink://`), so no other board's
build sees it.

Vendored for one change (#709): the Nordic UART characteristics use plain
`ESP_GATT_PERM_READ` / `ESP_GATT_PERM_WRITE` instead of the `*_ENCRYPTED`
permissions upstream sets without configuring pairing. Upstream's permissions
make macOS refuse every write. The change is marked `preOBD patch` in
`src/BleSerial.cpp`; everything else is upstream v1.0.4 unchanged.
