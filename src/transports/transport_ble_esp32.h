/*
 * transport_ble_esp32.h - ESP32-S3 BLE Transport
 *
 * Wraps ESP32_BleSerial into the TransportInterface abstraction.
 * Provides BLE UART service for ESP32-S3 and other BLE-only variants.
 *
 * Usage:
 *   BLETransportESP32 ble("preOBD");
 *   transportRegister(TRANSPORT_ESP32_BT, &ble);
 *
 * Note: Only available on ESP32-S3, ESP32-C3 (BLE-only chips)
 *
 * Sending is ours, not BleSerial's (#709). BleSerial notifies at the end of
 * every write(buf, n), so console text went out a byte or two per notify,
 * and it never checks for congestion, so the stack dropped most of a long
 * reply (a SYSTEM DUMP JSON arrived as ~3.5 KB of 10, and the link then
 * dropped). Here bytes collect into one notify-sized chunk (the link's MTU
 * less 3), a chunk goes out when it fills, on flush(), or once output has
 * paused for kIdleFlushMs, and each notify first waits while the stack
 * reports congestion (ESP_GATTS_CONGEST_EVT), as Espressif's SPP example
 * does. BleSerial still owns the service, advertising and receive.
 */

#ifndef TRANSPORT_BLE_ESP32_H
#define TRANSPORT_BLE_ESP32_H

#include "../core/transport_interface.h"

#if defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32C3)
#include <BleSerial.h>
#include <BLEDevice.h>
#include "../core/watchdog.h"

// Set from the BLE stack's task (the GATTS event handler), read by loop().
static volatile bool s_bleCongested = false;

static void bleGattsEvent(esp_gatts_cb_event_t event, esp_gatt_if_t, esp_ble_gatts_cb_param_t* param) {
    if (event == ESP_GATTS_CONGEST_EVT) s_bleCongested = param->congest.congested;
    else if (event == ESP_GATTS_DISCONNECT_EVT) s_bleCongested = false;
}

class BLETransportESP32 : public TransportInterface {
private:
    static constexpr size_t kChunkMax = 512;          // ATT payload at the largest MTU (515)
    static constexpr uint32_t kIdleFlushMs = 10;      // send a partial chunk after this pause
    static constexpr uint32_t kCongestWaitMs = 2000;  // then drop the chunk: a link this stuck is gone

    BleSerial bleSerial;
    const char* deviceName;
    bool initialized;
    uint8_t txBuf[kChunkMax];
    size_t txLen = 0;
    uint32_t lastWriteMs = 0;

    bool linkUp() { return initialized && bleSerial.connected(); }

    // One notify's payload: the peer's MTU less the 3-byte ATT header.
    size_t chunkSize() {
        const uint16_t mtu = bleSerial.Server->getPeerMTU(bleSerial.Server->getConnId());
        if (mtu <= 23) return 20;
        return (size_t)(mtu - 3) < kChunkMax ? (size_t)(mtu - 3) : kChunkMax;
    }

    void sendChunk() {
        if (txLen == 0) return;
        if (!linkUp()) { txLen = 0; return; }
        const uint32_t start = millis();
        while (s_bleCongested && linkUp() && millis() - start < kCongestWaitMs) {
            watchdogReset();
            delay(1);
        }
        if (linkUp() && !s_bleCongested) {
            bleSerial.TxCharacteristic->setValue(txBuf, txLen);
            bleSerial.TxCharacteristic->notify();
        }
        txLen = 0;
    }

public:
    BLETransportESP32(const char* name)
        : deviceName(name), initialized(false) {}

    // ========== TransportInterface Implementation ==========

    size_t write(uint8_t c) override {
        return write(&c, 1);
    }

    size_t write(const uint8_t* buffer, size_t size) override {
        if (!linkUp()) return 0;
        const size_t chunk = chunkSize();
        for (size_t i = 0; i < size; i++) {
            txBuf[txLen++] = buffer[i];
            if (txLen >= chunk) sendChunk();
        }
        lastWriteMs = millis();
        return size;
    }

    int available() override {
        if (!initialized) return 0;
        return bleSerial.available();
    }

    int read() override {
        if (!initialized) return -1;
        return bleSerial.read();
    }

    int peek() override {
        if (!initialized) return -1;
        return bleSerial.peek();
    }

    void flush() override {
        sendChunk();
    }

    const char* getName() const override {
        return "BLE_ESP32";
    }

    uint8_t getCapabilities() const override {
        return CAP_READ | CAP_WRITE | CAP_BINARY;
    }

    TransportState getState() const override {
        if (!initialized) return TRANSPORT_DISCONNECTED;
        // Cast away const to call non-const connected() method
        return const_cast<BleSerial&>(bleSerial).connected() ? TRANSPORT_CONNECTED : TRANSPORT_DISCONNECTED;
    }

    bool begin() override {
        if (!initialized) {
            bleSerial.begin(deviceName);
            BLEDevice::setCustomGattsHandler(bleGattsEvent);
            initialized = true;
        }
        return initialized;
    }

    void end() override {
        if (initialized) {
            bleSerial.end();
            initialized = false;
            txLen = 0;
        }
    }

    void update() override {
        // Send what's left once the writer pauses.
        if (txLen && millis() - lastWriteMs >= kIdleFlushMs) sendChunk();
    }
};

#endif // ESP32-S3 or ESP32-C3
#endif // TRANSPORT_BLE_ESP32_H
