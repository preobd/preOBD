// elm327_framed.h -- Routes framed-transport type 0x30 (ELM327) frames
// through the existing ELM327 AT/OBD parser and emits the response as a
// 0x30 frame on the originating transport.
//
// This is the framed-mode counterpart to the serial-port ELM327 output
// module (output_elm327.cpp). It lets a concurrent BLE client (Torque, OBD
// Fusion, RealDash) stream ELM327 data over the multiplexed UART *alongside*
// the webapp's text channel, instead of monopolizing the link in transparent
// mode. See ARCHITECTURE.md §3.6 (ELM327Transport).
//
// Design:
//   - Reuses ELM327Output unchanged, driven through an in-memory bridge
//     Stream. The parser does all I/O via Stream*, so a 0x30 frame's payload
//     is fed to the bridge's read buffer and the parser's response is captured
//     from the bridge's write buffer -- no parser duplication.
//   - A dedicated parser instance (separate from the serial-bound singleton)
//     keeps per-channel session state (echo/headers/...) independent of any
//     serial-port ELM327 binding.
//   - The whole module compiles to empty stubs unless both INCLUDE_FRAMED_TRANSPORT
//     and INCLUDE_ELM327 are set (the framed transport is the channel these
//     frames ride on; the parser is the ELM327 emulator).

#ifndef ELM327_FRAMED_H
#define ELM327_FRAMED_H

#include <stdint.h>
#include <stddef.h>
#include "framed_send.h"

namespace Elm327Framed {

// The frame type this module sends (FRAME_TYPE_HM10) and the most payload it
// puts in one frame. main.cpp static_asserts both against transports/ (the
// type and the smallest UART TX buffer): a bigger frame is refused forever and
// every later reply waits behind it (#528).
constexpr uint8_t kFrameType = 0x30;
constexpr size_t  kMaxFramePayload = 32;

// The ELM327-on-BLE output starts (output_manager.cpp, #612): bind the
// dedicated parser to the bridge Stream with a fresh session; it answers the
// inputs routed to `routeId`. stop(): 0x30 frames go unanswered.
void start(uint8_t routeId);
void stop();

// Called (via main.cpp) when a type 0x30 frame arrives on `link`. Runs
// the ELM327 parser synchronously on the payload and emits the response as
// one or more 0x30 frames back on `link` through `send`. Non-blocking: if `send`
// back-pressures, the unsent remainder is retried on the next 0x30 frame or
// by poll().
void handleInbound(const uint8_t* payload, uint16_t len, void* link, FramedSend send);

// Retry any response bytes a back-pressured sendFrame left queued (e.g. the
// request was pumped from inside a partially-written text frame, when
// emission defers to the next frame boundary -- see MuxTransport). Called
// from MuxTransport's frame-boundary and update paths; no-op when idle.
void poll(void* link, FramedSend send);

} // namespace Elm327Framed

#endif // ELM327_FRAMED_H
