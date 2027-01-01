/*
 * main.cpp - preOBD (Open Engine Monitoring System)
 * Main program loop
 */

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include "config.h"
#include "version.h"

// TEST_MODE_PIN is optional: when defined it provides a boot-time hardware
// trigger for scenario auto-activation; when omitted, the TEST CLI commands
// (INJECT/CLEAR/STOP/STATUS/<n>) remain fully available without burning a GPIO.
#include "core/platform.h"
#include "core/watchdog.h"
#include "core/reset_reason.h"
#include "core/loop_stats.h"
#include "core/ram_stats.h"

#include "sensors/calibration_types.h"
#include "sensors/sensor_library.h"
#include "config/system_config.h"
#include "buses/bus_manager.h"
#include "buses/bus_needs.h"
#include "buses/pinctrl/pin_owner.h"
#include "buses/serial_manager.h"   // also HW_SERIAL<n>: port number -> core UART object
#include "buses/pinctrl/pin_registry.h"
#include "transports/sd_manager.h"
#include "transports/sd_log_file.h"
#include "transports/ota_update.h"
#include "outputs/formats/output_sdlog.h"   // sdLogSetSink (#692)
#include "inputs/input.h"
#include "inputs/input_manager.h"
#include "inputs/pressure_reference.h"
#include "config/input_store.h"
#include "config/config_dirty.h"   // baseline at the end of setup() (#703)
#include "outputs/table/output_table.h"   // outputsSeedDefaults (#612)  // saveInputConfig/loadInputConfig/inputHoldsPin/storedInputBusNeeds (#402 step 2)
#include "console/console_input.h"
#include "rules/rules_manager.h"   // Control engine runtime (Rules)
#include "core/system_mode.h"        // System mode (CONFIG/RUN)
#if INCLUDE_USER_BUTTON
#include "console/user_button.h"
#endif
#include "outputs/display/display_manager.h"        // Display runtime state management
#if INCLUDE_LED
    #include "outputs/annunciator/rgb_led.h"
#endif
#include "outputs/table/output_base.h"
#include "outputs/formats/obd_query.h"
#include "outputs/annunciator/output_alarm.h"                   // alarmAcknowledge() — user button short press (#433)
#if INCLUDE_CAN
    #include "sensors/can/input_can.h"
    #include "buses/can_bus.h"
    #include "sensors/can/readers/can_scan.h"
#endif

// Transport abstraction layer
#include "core/message_api.h"
#include "transports/transport_registry.h"
#include "console/console_routing.h"
#include "core/log_tags.h"
#include "transports/transport_mux.h"
#include "transports/transport_serial.h"
#include "outputs/applink/status_broadcaster.h"
#include "outputs/applink/alarm_broadcaster.h"
#include "outputs/applink/action_broadcaster.h"
#include "outputs/applink/live_value_broadcaster.h"
#include "outputs/formats/elm327_framed.h"
#include "outputs/formats/realdash_framed.h"
#include "outputs/display/lcd_layout.h"  // LCD input selection (#480)
#ifdef ESP32
// Include appropriate Bluetooth transport for ESP32 variant
#if defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32C3)
    #include "transports/transport_ble_esp32.h"
#else
    #include "transports/transport_bluetooth_esp32.h"
#endif
#endif

// Global transport instances
SerialTransport usbSerial(&Serial, "USB", 115200);

// Hardware serial transports - created for all available ports
// Actual initialization happens in initConfiguredSerialPorts() based on config
#if NUM_SERIAL_PORTS >= 1
// Serial1 hosts the nRF52840 coprocessor link. MuxTransport handles two
// modes selected at boot from systemConfig.serial.framed_enabled_mask:
//   - transparent (default): byte-for-byte passthrough, compatible with
//     any BLE module (HM-10, stock Bluefruit, pre-framed nRF firmware)
//   - framed: nRF coprocessor binary protocol (ARCHITECTURE.md §3)
// Phase 3 software flow control (HOST_NRF_CTS_PIN) wraps both modes.
#if INCLUDE_FRAMED_TRANSPORT
// Flow control starts off: initSerialPort() turns it on once Serial1 holds
// HOST_NRF_CTS_PIN (setSerialFlowPinHook below, §12.5, #646).
MuxTransport hwSerial1(&HW_SERIAL1, "SERIAL1", 115200);
#if MUX_TX_QUEUE_BYTES > 0
#ifndef DMAMEM   // Teensy 4: RAM2; elsewhere ordinary RAM
#define DMAMEM
#endif
// Framed replies queue here and drain from loop() (#635). In RAM2 on Teensy 4:
// RAM1 is the stack's.
static DMAMEM uint8_t s_muxTxQueue[MUX_TX_QUEUE_BYTES];
#endif

// The send hook the framed formats take (outputs/formats/framed_send.h, #616):
// they include nothing from transports/, so the frame types and the size
// limit they were built against are checked here. A frame bigger than the
// smallest UART TX buffer is refused forever and stalls its sender (#528).
static_assert(Elm327Framed::kFrameType == FRAME_TYPE_HM10, "ELM327 frames ride type 0x30");
static_assert(RealdashFramed::kFrameType == FRAME_TYPE_HM10_STREAM, "RealDash frames ride type 0x31");
static_assert(Elm327Framed::kMaxFramePayload + FRAME_HEADER_BYTES + 1 <= kMuxMaxSendableFrame,
              "an ELM327 frame must fit the smallest UART TX buffer");
static_assert(RealdashFramed::kMaxFramePayload + FRAME_HEADER_BYTES + 1 <= kMuxMaxSendableFrame,
              "a RealDash 0x31 frame must fit the smallest UART TX buffer (#528)");
static bool sendOnMux(void* link, uint8_t type, const uint8_t* p, uint16_t n) {
    return static_cast<MuxTransport*>(link)->sendFrame(type, p, n);
}
#else
// No nRF coprocessor on this build — Serial1 is a plain transparent transport
// (byte-for-byte equivalent to MuxTransport's transparent mode), saving the
// ~1.6 KB of framed RX/TX/decoder buffers. See profile INCLUDE_FRAMED_TRANSPORT.
SerialTransport hwSerial1(&HW_SERIAL1, "SERIAL1", 115200);
#endif
// serial_manager owns Serial1's pin claim; this hands its transport the CTS
// pin while the claim holds, and -1 otherwise.
static void serial1FlowPin(int16_t pin) { hwSerial1.setFlowInPin(pin); }
#endif
#if NUM_SERIAL_PORTS >= 2
SerialTransport hwSerial2(&HW_SERIAL2, "SERIAL2", 115200);
#endif
#if NUM_SERIAL_PORTS >= 3
SerialTransport hwSerial3(&HW_SERIAL3, "SERIAL3", 115200);
#endif
#if NUM_SERIAL_PORTS >= 4
SerialTransport hwSerial4(&HW_SERIAL4, "SERIAL4", 115200);
#endif
#if NUM_SERIAL_PORTS >= 5
SerialTransport hwSerial5(&HW_SERIAL5, "SERIAL5", 115200);
#endif
#if NUM_SERIAL_PORTS >= 6
SerialTransport hwSerial6(&HW_SERIAL6, "SERIAL6", 115200);
#endif
#if NUM_SERIAL_PORTS >= 7
SerialTransport hwSerial7(&HW_SERIAL7, "SERIAL7", 115200);
#endif
#if NUM_SERIAL_PORTS >= 8
SerialTransport hwSerial8(&HW_SERIAL8, "SERIAL8", 115200);
#endif

#ifdef ESP32
// ESP32 Bluetooth transport (Classic or BLE depending on chip)
#if defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32C3)
    BLETransportESP32 btESP32("preOBD");
#else
    BluetoothTransportESP32 btESP32("preOBD");
#endif
#endif

// Declare output module functions
extern void initOutputModules();
extern void sendToOutputs(Input*);
extern void updateOutputs();

// Declare display functions
extern void initLCD();
extern void initOLED();
extern void updateLCD(Input**, int);
#if INCLUDE_DISPLAY
extern void clearLCD();

// Whether this image has a driver for `type`. A displayType carried over from
// another board (or a JSON import) may name a panel this firmware can't drive.
static bool displayDriverInImage(uint8_t type) {
#if INCLUDE_LCD
    if (type == DISPLAY_LCD) return true;
#endif
#if INCLUDE_OLED
    if (type == DISPLAY_OLED) return true;
#endif
    return false;
}
#endif

// System-mode observer (registered with setSystemModeObserver() below): the
// composition root's LCD/LED reaction to a CONFIG/RUN transition. Moved here
// from core/system_mode.cpp (#411) so core/ stays free of outputs/
// dependencies -- core/ only announces the transition.
void onSystemModeChange(SystemMode oldMode, SystemMode newMode) {
    if (newMode == MODE_CONFIG) {
        #if INCLUDE_DISPLAY
        // Clear LCD (message will be shown by loop if no sensors)
        clearLCD();
        #endif

        #if INCLUDE_LED
        // Set LED to CONFIG mode color (pulse or solid)
#if RGB_CONFIG_USE_PULSE
        rgbLedPulse(RGB_COLOR_CONFIG, RGB_PULSE_PERIOD_MS, PRIORITY_MODE);
#else
        rgbLedSolid(RGB_COLOR_CONFIG, PRIORITY_MODE);
#endif
        #endif
    } else {
        #if INCLUDE_DISPLAY
        // Clear LCD when entering RUN mode (sensors will update it)
        clearLCD();
        #endif

        #if INCLUDE_LED
        // Release CONFIG mode LED control, allow alarm system to take over
        rgbLedRelease(PRIORITY_MODE);
        #endif
    }
}

// Alarm logic module

// Test mode (if enabled)
#if INCLUDE_TEST_MODE
#include "sensors/simulate/test_mode.h"
#endif

// ===== TIME-SLICING STATE =====
// Tracks last execution time for each time-sliced operation
static uint32_t lastInputRead[MAX_INPUTS];  // Per-sensor read timing
#if INCLUDE_ALARMS
#endif
#if INCLUDE_DISPLAY
static uint32_t lastLCDUpdate = 0;
#endif

// ===== TIME-SLICED OPERATION FUNCTIONS =====
// Extract repetitive time-slice checks into named functions for clarity

// Update LCD display in CONFIG mode
static void updateConfigModeDisplay(uint32_t now) {
    #if INCLUDE_DISPLAY
    if (isDisplayActive() && now - lastLCDUpdate >= LCD_UPDATE_INTERVAL_MS) {
        static Input* inputPtrs[MAX_INPUTS];
        uint8_t activeCount = 0;
        for (uint8_t i = 0; i < MAX_INPUTS; i++) {
            // CONFIG: every configured input, disabled ones as "CFG"; a hidden
            // one (DISPLAY DISABLE) takes no cell (#480).
            if (lcdShowsInput(inputs[i].pin != 0xFF, inputs[i].flags.isEnabled, inputs[i].flags.display, true)) {
                inputPtrs[activeCount++] = &inputs[i];
            }
        }
        updateLCD(inputPtrs, activeCount);
        lastLCDUpdate = now;
    }
    #endif
}

// Read sensors at their individual configured intervals
static void updateSensors(uint32_t now) {
    for (uint8_t i = 0; i < MAX_INPUTS; i++) {
        // isEnabled alone is not enough: a slot is only readable once
        // setInputSensor() has installed readFunction. Match the guard
        // readAllInputs() already uses (input_manager.cpp) so a
        // half-initialized slot can never be dispatched into. See #361.
        if (inputs[i].pin == 0xFF) continue;
        if (!inputs[i].flags.isEnabled) continue;
        if (inputs[i].readFunction == nullptr) continue;

        // Get sensor-specific minimum read interval
        const SensorInfo* sensorInfo = getSensorByIndex(inputs[i].sensorIndex);
        uint16_t interval = sensorInfo ? pgm_read_word(&sensorInfo->minReadInterval) : SENSOR_READ_INTERVAL_MS;

        // Check if enough time has elapsed for this sensor
        if (now - lastInputRead[i] >= interval) {
            readInputNow(inputs[i]);   // + the pressure reference (#639)
            lastInputRead[i] = now;
        }
    }
}

// (Legacy per-input alarm engine retired — alarms are control-engine Rules,
// evaluated in updateControlEngine() below.)

// Evaluate control-engine Rules against live inputs (independent of INCLUDE_ALARMS
// — the engine is also active when only relays are compiled in). Drives nothing
// yet: state is observable via the RULE CLI until the annunciator/actions land.
static void updateControlEngine(uint32_t now) {
    #if INCLUDE_RULES_ENGINE
    static uint32_t lastControlUpdate = 0;
    if (now - lastControlUpdate >= ALARM_CHECK_INTERVAL_MS) {
        rulesManagerUpdate(now);
        rulesActionsUpdate(isInConfigMode());  // drive actions; suppressed in CONFIG
        // Ack lapses must happen (and reach the status frame, #455) even
        // with the Alarm output module disabled, whose update is the other
        // caller — clients no longer poll ALARM STATUS to force it.
        alarmAckHousekeeping();
        lastControlUpdate = now;
    }
    #endif
}


// Update LCD display in RUN mode
static void updateDisplay(uint32_t now) {
    #if INCLUDE_DISPLAY
    if (isDisplayActive() && now - lastLCDUpdate >= LCD_UPDATE_INTERVAL_MS) {
        static Input* inputPtrs[MAX_INPUTS];
        uint8_t activeCount = 0;
        for (uint8_t i = 0; i < MAX_INPUTS; i++) {
            if (lcdShowsInput(inputs[i].pin != 0xFF, inputs[i].flags.isEnabled, inputs[i].flags.display, false)) {
                inputPtrs[activeCount++] = &inputs[i];
            }
        }
        updateLCD(inputPtrs, activeCount);
        lastLCDUpdate = now;
    }
    #endif
}

// Update test mode (wrapper for conditional compilation)
static void updateTestMode_Wrapper() {
    #if INCLUDE_TEST_MODE
    if (isTestModeActive()) {
        updateTestMode();
    }
    #endif
}

void setup() {

    // Snapshot why we reset before anything can clear or overwrite the
    // hardware reset-cause registers (#454).
    resetReasonCapture();
    ramStatsPaint();   // RAM high-water marks, reported by VERSION (STM32; ESP32 keeps its own)

    // Initialize serial for debugging
    Serial.begin(115200);
    platformWaitForConsole();   // up to 3 s for a terminal, if a computer is connected

    // ESP32's EEPROM reads nothing until its buffer exists (#704).
    eepromStoreBegin();

    // Initialize system config (loads from EEPROM or uses defaults from config.h)
    // MUST happen before routingApplyConfig() so it applies the stored transports
    initSystemConfig();

    // Initialize pin registry FIRST - before any code registers pins
    // This was previously called later, which caused the registry to be cleared
    // after serial ports had already registered their pins
    initPinRegistry();

    // Configured inputs never enter the pin registry (mega2560 has no RAM for
    // them), and a stored-but-not-yet-started BUS selection isn't in it either
    // — hand pin_owner two probes to ask instead (#385, #379). Registered here,
    // BEFORE registerSystemPins() and every claim after it, so every claimant —
    // including the wired-bus Tier-1 reservation two lines down — sees the
    // full truth from the first pin claim of the boot, not from whichever line
    // used to come after it. inputHoldsPin() is safe to register this early:
    // it answers off the STORED config until initInputManager() makes inputs[]
    // the live table (#385's fix), so it never lies for lack of that not having
    // run yet the way it silently did before.
    setPinOwnerInputProbe(inputHoldsPin);
    setPinOwnerBusProbe(storedBusHoldsPin);

    // The transport registry asks this instead of calling buses/serial_manager.h
    // directly (#418). Registered early, alongside the other boot-order-sensitive
    // probes above: the first possible use is a CONSOLE/LOG TRANSPORT
    // or LIST TRANSPORTS, both CLI commands that can't run before setup()
    // finishes, but this repo has a history of boot-order regressions here
    // (#352, #368, #369) so it is wired up as early as the driver exists.
    setSerialPortActiveProbe(isSerialPortActive);
#if NUM_SERIAL_PORTS >= 1
    // Before initConfiguredSerialPorts(): the claim it makes switches CTS on
    setSerialFlowPinHook(serial1FlowPin);
#endif
    // msg's two streams write where the console and the log say (#612 2b-2)
    setMessageSinkResolver(PLANE_CONTROL, consoleSink);
    setMessageSinkResolver(PLANE_DEBUG, logSink);
    // Stream outputs on USB pause while the console has fallen back to it
    setOutputConsoleFallbackProbe(consoleOnUsbFallback);

    // ---- Bus need vote, computed here so registerSystemPins() (next) can
    // gate its Tier-1 *_WIRED_BUS reservation on it (#394) --------------------
    //
    // Both voters are already available this early: storedInputBusNeeds()
    // reads the EEPROM records directly (it is explicitly written to run
    // before inputs[] is populated — see its comment in input_manager.cpp),
    // and systemConfig.displayType was loaded by initSystemConfig() above.
    // acquireRequiredBuses() at the bottom of this function reuses this same
    // value rather than recomputing it — the vote must not change between the
    // two call sites.
    uint8_t busNeeds = storedInputBusNeeds();
    #if INCLUDE_DISPLAY
    // The display votes only where its driver is in the image: a displayType
    // carried over from another board can't be served by a firmware that has no
    // code for that panel, and must not hold that board's SDA/SCL hostage.
    if (displayDriverInImage(systemConfig.displayType)) {
        busNeeds |= busNeedsForDisplayType(systemConfig.displayType);
    }
    #endif
    // An SD card on an external CS is an SPI device like any other: it votes
    // here so MOSI/MISO/SCK are owned before initSD() starts the card (#381).
    #if SUPPORTS_SD
    busNeeds |= busNeedsForSdPin(SD_PIN);
    #endif
    // So is an MCP2515 (wiring.ini CAN_CS_0, #658): its library starts SPI by
    // itself, so the bus is owned first. initConfiguredCANBuses() below refuses
    // the CAN bus if it didn't come up.
    #if INCLUDE_CAN && !PROFILE_HAS_NATIVE_CAN
    busNeeds |= busNeedsForCanCs(CAN_CS_0);
    #endif

    // Register system pins in the pin registry. Includes the Tier-1 wired-bus
    // reservation (#379) when a *_WIRED_BUS declaration is in effect AND the
    // stored configuration actually needs that bus (#394) — see the comment
    // in system_config.cpp for why both conditions are required.
    registerSystemPins(busNeeds);

    // Enlarge Serial1's RX buffer BEFORE it is opened. The nRF drains one
    // 261-byte frame at a time and the CLI can block this loop for a whole
    // frame time while echoing, so the stock buffer (64 B on Teensy, 256 B
    // on ESP32) overruns during a bulk inbound transfer -- a hardware loss
    // that desyncs the framer (#449). Four frames of slack covers one
    // blocked frame time with margin; no HW flow control is available on
    // this pin (ARCHITECTURE.md §7.1). Both APIs must precede begin():
    // Teensy's addMemoryForRead() resets the ring head/tail without masking
    // the RX interrupt, so calling it on a live port drops whatever has
    // already arrived and can race the ISR.
#if INCLUDE_FRAMED_TRANSPORT && NUM_SERIAL_PORTS >= 1
    if (systemConfig.serial.framed_enabled_mask & (1 << 0)) {
#  if defined(__IMXRT1062__) || defined(__MK66FX1M0__)
        static uint8_t serial1RxSlack[1024];
        Serial1.addMemoryForRead(serial1RxSlack, sizeof(serial1RxSlack));
#  elif defined(ESP32)
        Serial1.setRxBufferSize(1024);
#  endif
        // STM32: no runtime API. SERIAL_RX_BUFFER_SIZE is a -D in board.ini
        // and applies to every UART the core instantiates.
    }
#endif

    // Initialize configured serial ports based on SystemConfig.serial
    // This replaces the old hardcoded Serial1.begin() / Serial2.begin() calls
    initConfiguredSerialPorts();

    // Apply framed-mode setting for the nRF coprocessor link. Default zero
    // = transparent passthrough (backwards-compatible with HM-10/stock
    // Bluefruit/pre-framed nRF firmware). Set via the CLI:
    //   BUS SERIAL <port> FRAMED ENABLE
#if INCLUDE_FRAMED_TRANSPORT && NUM_SERIAL_PORTS >= 1
    // Only on a port that started: the status/alarm/live broadcasters call
    // hwSerial1.sendFrame() directly every loop, not through the console, and a
    // write to a never-begun Teensy 4 UART is a hard fault (#558).
#if MUX_TX_QUEUE_BYTES > 0
    hwSerial1.attachTxQueue(s_muxTxQueue, sizeof(s_muxTxQueue));
#endif
    hwSerial1.setFramedEnabled((systemConfig.serial.framed_enabled_mask & (1 << 0)) &&
                               isSerialPortActive(1));
#endif

    // Register the transports (transports/transport_registry.h): USB serial always
    transportRegister(TRANSPORT_USB_SERIAL, &usbSerial);

    // Register all available hardware serial transports
    // They will only be usable if enabled via BUS SERIAL command
#if NUM_SERIAL_PORTS >= 1
    transportRegister(TRANSPORT_SERIAL1, &hwSerial1);
#endif
#if NUM_SERIAL_PORTS >= 2
    transportRegister(TRANSPORT_SERIAL2, &hwSerial2);
#endif
#if NUM_SERIAL_PORTS >= 3
    transportRegister(TRANSPORT_SERIAL3, &hwSerial3);
#endif
#if NUM_SERIAL_PORTS >= 4
    transportRegister(TRANSPORT_SERIAL4, &hwSerial4);
#endif
#if NUM_SERIAL_PORTS >= 5
    transportRegister(TRANSPORT_SERIAL5, &hwSerial5);
#endif
#if NUM_SERIAL_PORTS >= 6
    transportRegister(TRANSPORT_SERIAL6, &hwSerial6);
#endif
#if NUM_SERIAL_PORTS >= 7
    transportRegister(TRANSPORT_SERIAL7, &hwSerial7);
#endif
#if NUM_SERIAL_PORTS >= 8
    transportRegister(TRANSPORT_SERIAL8, &hwSerial8);
#endif

#ifdef ESP32
    if (btESP32.begin()) {
        transportRegister(TRANSPORT_ESP32_BT, &btESP32);
        msg.debug.info(TAG_BT, "ESP32 Bluetooth initialized");
    } else {
        msg.debug.warn(TAG_BT, "ESP32 Bluetooth failed to initialize");
    }
#endif
    routingApplyConfig();   // the stored console and log transports, and the log filter
    transportsBegin();      // then begin() every registered transport
    flushSystemConfigBootDiagnostics();
    // Every pin claim made above — registerSystemPins() (:289) and
    // initConfiguredSerialPorts() (:293) both run before the transports are
    // begun — buffered its refusal, if any, instead of printing to a console
    // with nowhere to send it (#396). Replay now that a transport
    // exists; every claim after this point prints immediately, as before.
    flushPinOwnerBootDiagnostics();
    // INVARIANT: every broadcaster's init() below runs BEFORE initInputManager()
    // (further down this function) sentinel-fills and loads inputs[], and
    // before the control tables (rules[]/actions[]) are loaded with them.
    // Nothing in these init()s may read inputs[], rules[], or actions[] —
    // BSS-zero is indistinguishable from real data (pin==0 looks like a
    // configured digital-pin-0 input; id==0 looks like a configured
    // rule/action) — so each one primes its broadcaster with a CONSTANT
    // instead. Reading the table here was #352 (LiveValueBroadcaster read
    // occupancy off the not-yet-loaded table and phantom-cleared every unused
    // slot for a minute after boot); see live_value_broadcaster.cpp:130-138
    // and action_broadcaster.cpp:117-122 for the per-broadcaster reasoning,
    // and #369 for why this comment and the boot-order test fixtures
    // (test/test_broadcaster/, test/test_action_broadcaster/,
    // test/test_live_value_broadcaster/, boot_order_fixture.h) exist — no
    // green suite would have caught a regression here otherwise, because
    // every broadcaster test configured its table BEFORE calling init().
    // ASSERT_INPUTS_TABLE_LIVE() (input_manager.h) backstops this at each
    // table-reading function in DEBUG/NATIVE_TEST builds.
    StatusBroadcaster::init();
    AlarmBroadcaster::init();
    ActionBroadcaster::init();
    LiveValueBroadcaster::init();
#if INCLUDE_FRAMED_TRANSPORT
    // Frame-handler registration (#411 item 4): transport_mux no longer
    // reaches into these broadcasters directly (the defect #401 named) --
    // it dispatches inbound frames through the tables declared in
    // transports/transport_mux.h, and this composition root is where the wiring
    // happens, same as setPinOwnerInputProbe() (:300) and
    // setSystemModeObserver() (:587). MUST run before hwSerial1 can dispatch
    // any inbound frame -- i.e. before loop() starts pumping it; placed
    // here, immediately after the two init() calls above, so each callback
    // is registered the moment it becomes safe to invoke. A feature that
    // compiled out its broadcaster (INCLUDE_RULES_ENGINE off for Action,
    // e.g.) still runs this line -- handleInbound()/resync() are no-op
    // stubs in that case (see action_broadcaster.h), matching the
    // unconditional direct calls this replaces.
    // Action writes don't reply on the link they came in on (the confirmation
    // goes out with the broadcaster's next tick), so the transport is unused.
    setMuxFrameHandler(FRAME_TYPE_RELAY, [](const uint8_t* p, uint16_t n, MuxTransport&) {
        ActionBroadcaster::handleInbound(p, n);
    });
    // ELM327 over BLE (#616): 0x30 requests are answered on the same link, and
    // a reply that had to wait for a frame boundary goes out at the next one.
    // Both are no-op stubs when INCLUDE_ELM327 is off.
    setMuxFrameHandler(FRAME_TYPE_HM10, [](const uint8_t* p, uint16_t n, MuxTransport& from) {
        Elm327Framed::handleInbound(p, n, &from, sendOnMux);
    });
    setMuxFrameBoundaryHandler([](MuxTransport& from) { Elm327Framed::poll(&from, sendOnMux); });
#if INCLUDE_OTA
    // Firmware updates over BLE: 0x20 in, 0x21 out, on the nRF link (M2).
    setMuxFrameHandler(FRAME_TYPE_OTA_DATA, [](const uint8_t* p, uint16_t n, MuxTransport&) {
        otaHandleFrame(p, n);
    });
    otaSetFramedLink(&hwSerial1, sendOnMux);
#endif
    RealdashFramed::setSender(sendOnMux, &hwSerial1);   // RealDash on BLE sends on the nRF link
    addMuxResyncHandler(ActionBroadcaster::resync);
    addMuxResyncHandler(LiveValueBroadcaster::resync);
    addMuxResyncHandler(AlarmBroadcaster::resync);   // held alarms for a late central (#430)
    addMuxResyncHandler(StatusBroadcaster::resync);  // ack/config generations now (#455)
#endif
    // Only a reset nobody asked for gets a line at boot, and it goes first so
    // it isn't lost in the banner; VERSION has the full detail (#454).
    if (resetReasonAbnormal()) {
        msg.control.println();
        msg.control.print(F("!! "));
        printResetReason(msg.control);
    }
    msg.control.println();
    msg.control.println(F("                 ____  ___  ___  "));
    msg.control.println(F("   ___  _______ / __ \\/ _ )/ _ \\ "));
    msg.control.println(F("  / _ \\/ __/ -_) /_/ / _  / // / "));
    msg.control.println(F(" / .__/_/  \\__/\\____/____/____/  "));
    msg.control.println(F("/_/                              "));
    msg.control.println();    
    msg.control.println(F("Open Vehicle Monitoring ==============="));
    msg.control.print(F("Firmware version "));
    msg.control.println(firmwareVersionString());
    msg.control.println();

    // Configure ADC for this platform
    setupADC();
    msg.debug.info(TAG_ADC, "ADC configured");

    // ---- Bus ownership is settled HERE, in one pass, before any client ------
    //
    // First the explicit selections (`BUS I2C <n>` / `BUS SPI <n>` / CAN), then
    // every bus the stored CONFIGURATION needs. The voters are the stored input
    // records — via each sensor's declared requirement — and the display, which
    // is one more voter with no special status: an add-on LCD must not be what
    // decides whether this board has an I2C bus (#358).
    //
    // Doing both before initLCD() and before loadInputConfig()'s record loop is
    // the point: SDA/SCL are reserved before any stored pin is validated, so the
    // outcome cannot depend on which client initializes first, or in what order
    // the records happen to sit in EEPROM.
    //
    // busNeeds was already computed above, before registerSystemPins() (#394) —
    // reused here rather than recomputed so the two call sites can never see a
    // different vote.
    initConfiguredBuses();
    acquireRequiredBuses(busNeeds);
    deselectStoredThermocouples();   // before the MCP2515 and the SD card start (#769)
#if !PROFILE_HAS_NATIVE_CAN
    // An SPI CAN controller needs the SPI bus up first, so its CAN bus is
    // claimed after the vote above is served (#658). Native CAN stays inside
    // initConfiguredBuses(): its bus-vs-bus pin order is §12.4's.
    initConfiguredCANBuses();
#endif

    // storedInputBusNeeds() is not wasted work now that #377 removed the
    // DEFAULT_*_BUS guess: acquireRequiredBuses() can legitimately come back
    // empty-handed, so the pre-scan changes verb from "acquire" to "diagnose" —
    // an unmet need is reported rather than silently leaving a configured sensor
    // unable to read.
    //
    // That reporting belongs INSIDE acquire*(), not here. There are two distinct
    // ways to come back with no bus — "I refused to guess" and "you named a bus
    // and it could not start" — and only acquire*() can tell them apart; a test
    // out here sees the same nullptr for both. Doing it here anyway is what made
    // a pin conflict on a DECLARED bus report "no I2C bus declared or selected",
    // telling the user their declaration did not exist. acquireRequiredBuses()
    // above already covers every bit in busNeeds, so this needs no line of its own.

    // Initialize display. The bus it needs, if any, is already up and owned by
    // the pass above; initLCD()'s acquireI2C() is now just a lookup.
    //
    // INCLUDE_LCD means the driver is in the image, NOT that a screen is fitted —
    // nothing at compile time can know that, which is why there is no wiring flag
    // for it. The runtime CONFIGURATION is displayType, so gate the actual
    // bring-up on that: a board with DISPLAY TYPE NONE must not acquire the I2C
    // bus, and its SDA/SCL pins stay free for inputs (#351).
    // displayEnabled remains the on/off toggle, handled by initDisplayManager().
    #if INCLUDE_DISPLAY
    if (displayDriverInImage(systemConfig.displayType)) {
        if (systemConfig.displayType == DISPLAY_OLED) initOLED();
        else initLCD();
    } else if (systemConfig.displayType != DISPLAY_NONE) {
        // A type this firmware can't drive, e.g. OLED from a JSON config made
        // on another board. Say so rather than "no display configured".
        msg.control.println(F("Note: the configured display type isn't supported by this firmware (DISPLAY TYPE to change it)"));
    } else {
        // The board can drive a display but none is declared. Say so: a fitted
        // display would otherwise stay dark with no explanation, and DISPLAY
        // STATUS reports "Enabled" (the on/off toggle) either way, so nothing
        // else on the board would tell the user what is wrong.
#if INCLUDE_LCD && INCLUDE_OLED
        msg.control.println(F("Note: no display configured (DISPLAY TYPE LCD or OLED to enable one)"));
#elif INCLUDE_OLED
        msg.control.println(F("Note: no display configured (DISPLAY TYPE OLED to enable one)"));
#else
        msg.control.println(F("Note: no display configured (DISPLAY TYPE LCD to enable one)"));
#endif
        // Not "the I2C pins are free": since #358 an I2C SENSOR brings the bus up
        // on its own, so the display's absence no longer decides that either way.
        msg.control.println(F("  The display is not holding an I2C bus. BUS I2C shows what is."));
    }
    #endif

    // Initialize CAN input subsystem (if enabled)
    #if INCLUDE_CAN
    if (initCANInput()) {
        msg.debug.info(TAG_CAN, "CAN input subsystem initialized");
    }
    #endif

    // The watchdog runs from here on, in every mode on every board (#541):
    // 8 s for the rest of setup(), then setMode() picks 2 s (RUN) or 8 s
    // (CONFIG). Earlier init (buses, CAN, transports) is not covered, as before.
    watchdogStart();

#if INCLUDE_OTA
    // Firmware update: report what the bootloader did, resume a transfer (OTA_PLAN.md §6).
    otaBegin();
#endif

    // Initialize SD card (shared by SD logging and JSON config)
    initSD();
    #if INCLUDE_SD_LOGGING
    sdLogSetSink(sdLogFile());   // the SD logger writes its files on the card (#692)
    sdLogFindLastNumber();       // here, while nothing waits on loop() (#755)
    #endif

    // Initialize input manager (loads from EEPROM or config.h)
    bool eepromConfigLoaded = initInputManager();
    // A blank or rejected store has no outputs: start from the defaults
    // (a runtime LOAD that fails leaves the live table alone, #612)
    if (!eepromConfigLoaded) outputsSeedDefaults();

#if INCLUDE_RULES_ENGINE
    // Arm Rules from EEPROM now that SystemConfig + inputs are loaded (boot-load).
    rulesManagerInit(millis());
    rulesActionsInit();   // action run state only; pins are claimed, then configured, by the late rulesSyncActionPins()
#endif

#if INCLUDE_USER_BUTTON
    initUserButton();
#endif

    initDisplayManager();

    // Initialize RGB LED indicator
    #if INCLUDE_LED
    initRGBLed();
    #endif

    // Initialize output modules
    initOutputModules();

    // Build OBD-II PID lookup table (shared by CAN and ELM327 output paths).
    // Called unconditionally so it works even when CAN output is not enabled.
    obdQuery_buildLookupTable();

    // (ELM327 over BLE starts through its output record in initOutputModules.)

    // Wait for sensors to stabilize
    msg.debug.info(TAG_SENSOR, "Waiting for sensors to stabilize...");
    // Feed the watchdog across the wait: nothing else feeds it until the end
    // of setup(). (Before #541 this ran on a 2 s Teensy 4 watchdog with ~100 ms
    // of margin; boot is 8 s now, but the feed costs nothing.)
    // MAX6675 still gets its full ~1 s (needs ~220 ms for the first conversion).
    for (uint8_t i = 0; i < 10; i++) {
        delay(100);
        watchdogReset();
    }

    // Initialize per-sensor read timers (all start at 0)
    for (uint8_t i = 0; i < MAX_INPUTS; i++) {
        lastInputRead[i] = 0;
    }

    msg.debug.info(TAG_SYSTEM, "Initialization complete!");

    // ===== TEST MODE ACTIVATION =====
#if INCLUDE_TEST_MODE
    // Initialize test mode system
    initTestMode();

    // Boot-time hardware trigger is optional — only when a profile defines
    // TEST_MODE_PIN. CLI-driven injection works regardless.
    #ifdef TEST_MODE_PIN
    // Only a trigger that holds its pin is read (§12.5, #646): refused, the
    // pin is a sensor's, and one that sits LOW would start simulated data in
    // RUN with the relays following it. The refusal was reported at boot.
    const bool triggerHeld = builtinPinHeld(BPK_TEST_MODE);
    bool triggered = false;
    if (triggerHeld) {
        pinMode(TEST_MODE_PIN, INPUT_PULLUP);   // pulled LOW = trigger
        delay(10);  // Allow pin to stabilize
        triggered = digitalRead(TEST_MODE_PIN) == LOW;
    }

    if (!triggerHeld) {
        msg.debug.info(TAG_SYSTEM, "Test mode available (CLI injection; TEST_MODE_PIN refused, not read)");
    } else if (triggered) {
        msg.debug.info(TAG_SYSTEM, "TEST MODE TRIGGER DETECTED!");

        // List available scenarios
        listTestScenarios();

        // Start default scenario (if not 0xFF)
        #if DEFAULT_TEST_SCENARIO != 0xFF
        startTestScenario(DEFAULT_TEST_SCENARIO);
        #else
        msg.debug.info(TAG_SYSTEM, "Test mode initialized but no default scenario set.");
        msg.debug.info(TAG_SYSTEM, "Use serial commands to start a scenario.");
        #endif
    } else {
        msg.debug.info(TAG_SYSTEM, "Test mode available (pin %d is HIGH, normal operation)", TEST_MODE_PIN);
    }
    #else
    msg.debug.info(TAG_SYSTEM, "Test mode available (CLI injection; no hardware trigger pin)");
    #endif
#endif

    consoleInputInit();   // the console's line per source, the banner and the first prompt

    // The boot mode is decided before the action pins are claimed: a relay's
    // starting level depends on it (#669 — CONFIG holds rule-driven relays
    // OFF, #268). detectBootMode() only reads its arguments and prints.
#if INCLUDE_USER_BUTTON
    const bool buttonDown = userButtonDownNow();
#else
    const bool buttonDown = false;
#endif
    SystemMode bootMode = detectBootMode(eepromConfigLoaded, buttonDown);

#if INCLUDE_RULES_ENGINE
    // Register action target pins LAST — after every hardware-fixed pin (system,
    // bus, RGB, serial) is in the registry — so a stray action target is flagged
    // as a conflict rather than silently winning a pin those subsystems need.
    // isInConfigMode() isn't set up yet: pass the mode the loop will run in.
    rulesSyncActionPins(bootMode == MODE_CONFIG);
#endif

    // Initialize system mode.
    // setSystemModeObserver() MUST run before the first setMode() call below
    // (the boot-time transition) -- registering later finds no observer and
    // silently drops the LCD clear / LED colour for that transition (#411).
    setSystemModeObserver(onSystemModeChange);
    initSystemMode();
    setMode(bootMode);

    msg.debug.info(TAG_SYSTEM, "Watchdog %u ms (%s)", (unsigned)watchdogTimeoutMs(),
                   bootMode == MODE_RUN ? "RUN" : "CONFIG");

    // Boot is one reporting episode for the no-bus guidance; everything past
    // this point is interactive. Re-arm so configuring an I2C/SPI input at the
    // CLI with no bus available says what to run, instead of being silenced by
    // a boot that already printed it once (#377).
    rearmBusDiagnostics();

    // Same boundary, for pin ownership: every boot-time claim has now been made,
    // so a conflict from here on is one the user is creating interactively, not
    // a stored config that disagrees with the hardware. Switches pinsConflict()
    // off the rank-based "stale configuration" wording (ARCHITECTURE.md §12.4).
    pinOwnerBootComplete();

    // Last: every boot-time load, repair and default is in RAM now, and the
    // next boot will redo them the same way, so this is the clean state (#703).
    configDirtyAdoptBaseline();
}

void loop() {
    // Get current time once per loop
    uint32_t now = millis();
    loopStatsTick(micros());   // how long the last pass took, for SYSTEM STATUS

    // Reset watchdog at start of every loop iteration
    watchdogReset();

    platformLoopService();   // per-loop core workarounds (STM32 USB receive)

    transportsUpdate();   // housekeeping for every started transport (the mux pumps frames)
    consolePump();        // then commands from every console source (and a JSON IMPORT's timeout)
#if INCLUDE_OTA
    otaLoop();            // confirm a new firmware, copy the update backup (both modes)
#endif

    // Push system status to framed peers (nRF coprocessor). Cheap no-op when
    // the transport is in transparent mode; placed before the CONFIG-mode
    // early return so heartbeats fire in both modes.
    StatusBroadcaster::tick();
    AlarmBroadcaster::tick();
    ActionBroadcaster::tick();
    LiveValueBroadcaster::tick();

    // Process button events (short press = acknowledge the sounding alarm(s),
    // long press = toggle display). The short press and `ALARM SILENCE` share
    // alarmAcknowledge() so button and remote behave identically (#433).
#if INCLUDE_USER_BUTTON
    ButtonPress buttonEvent = updateUserButton();
    if (buttonEvent == BUTTON_LONG_PRESS) {
        toggleDisplayRuntime();
    } else if (buttonEvent == BUTTON_SHORT_PRESS) {
        alarmAcknowledge();
    }
#endif

    // CONFIG mode is a write-gate, NOT a stop-the-world freeze (#268). The
    // engine keeps running in both modes so live consumers — OBD/ELM, CAN
    // broadcast, RealDash, and the webapp's live values — stay fresh even
    // while a config client is connected. (Previously a CONFIG early-return
    // froze updateSensors(), which is why a connected webapp stalled Torque's
    // readings — see #266.) Gated in CONFIG: physical actuation
    // (control-engine Actions via rulesActionsUpdate() + the alarm buzzer
    // self-suppress so disconnected/test sensors on the bench can't flip
    // relays or sound the buzzer), and
    // the recording/serial outputs — serial CSV (shared-terminal usability)
    // and SD logging (CONFIG is setup, not operation; don't persist bench
    // junk into the drive log) both self-silence in CONFIG.
    #if INCLUDE_CAN
    canBusesUpdate();  // The one CAN reader: frames to CAN input and OBD (#612)
    updateCANInput();  // CAN input's polls
    updateCANScan();   // No-op unless a CONFIG-mode SCAN is active
    #endif
    updateSensors(now);
    updateControlEngine(now);
    sendToOutputs(now);  // Data-driven time-sliced output sending
    if (isInConfigMode()) {
        updateConfigModeDisplay(now);
    } else {
        updateDisplay(now);
    }
    updateOutputs();     // Housekeeping: drain buffers, handle RX

    // Update RGB LED effects (non-blocking)
    #if INCLUDE_LED
    updateRGBLed();
    #endif

    // Update test mode if active
    updateTestMode_Wrapper();

    // NO DELAY - loop runs as fast as possible
    // Time-slicing controls when operations execute
}
