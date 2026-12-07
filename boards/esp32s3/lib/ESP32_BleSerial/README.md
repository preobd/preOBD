# ESP32_BleSerial (vendored, patched)

[avinabmalla/ESP32_BleSerial](https://github.com/avinabmalla/ESP32_BleSerial)
v1.0.4, MIT (`LICENSE.txt`), used by the ESP32-S3's BLE console
(`src/transports/transport_ble_esp32.h`). It lives in the board's folder and
only `esp32s3dev` lists it (`board.ini`, `symlink://`), so no other board's
build sees it.

Two changes, each marked `preOBD patch`:

- **#709:** plain `ESP_GATT_PERM_READ` / `ESP_GATT_PERM_WRITE` instead of the
  `*_ENCRYPTED` permissions upstream sets without configuring pairing, which
  made macOS refuse every write.
- **#714:** the HM-10 layout instead of the Nordic UART Service: service FFE0
  with one characteristic FFE1 (read, write, write without response,
  notify) for both directions (`src/BleSerial.h`, `src/BleSerial.cpp`). BLE
  OBD apps look for it, and the webapp connects to it like any HM-10.

Everything else is upstream v1.0.4 unchanged. preOBD sends through
`TxCharacteristic` itself (`transport_ble_esp32.h`), not through BleSerial's
`write()`/`flush()`.
