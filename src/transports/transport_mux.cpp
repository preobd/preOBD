#include "transport_mux.h"

#include "../config.h"

#if INCLUDE_FRAMED_TRANSPORT

#include <stdint.h>
#include <string.h>

namespace {

// Frame-handler table (#411 item 4) -- see transport_mux.h for the
// registration contract. Zero-initialized; an unregistered frameType or a
// nullptr handler simply finds nothing to call, matching the "no-op when
// the feature is compiled out" behaviour the direct calls used to rely on
// (an off feature registers nothing).
struct MuxFrameHandlerSlot {
    uint8_t frameType;
    MuxFrameHandler handler;
};
MuxFrameHandlerSlot muxFrameHandlers[kMaxMuxFrameHandlers] = {};
uint8_t muxFrameHandlerCount = 0;

MuxResyncHandler muxResyncHandlers[kMaxMuxResyncHandlers] = {};
uint8_t muxResyncHandlerCount = 0;

MuxFrameBoundaryHandler muxFrameBoundaryHandler = nullptr;

void dispatchMuxFrameHandler(uint8_t frameType, const uint8_t* payload, uint16_t len,
                             MuxTransport& from) {
    for (uint8_t i = 0; i < muxFrameHandlerCount; ++i) {
        if (muxFrameHandlers[i].frameType == frameType) {
            if (muxFrameHandlers[i].handler) muxFrameHandlers[i].handler(payload, len, from);
            return;
        }
    }
}

void notifyMuxResync() {
    for (uint8_t i = 0; i < muxResyncHandlerCount; ++i) {
        if (muxResyncHandlers[i]) muxResyncHandlers[i]();
    }
}

} // namespace

void setMuxFrameHandler(uint8_t frameType, MuxFrameHandler handler) {
    for (uint8_t i = 0; i < muxFrameHandlerCount; ++i) {
        if (muxFrameHandlers[i].frameType == frameType) {
            muxFrameHandlers[i].handler = handler;
            return;
        }
    }
    if (muxFrameHandlerCount < kMaxMuxFrameHandlers) {
        muxFrameHandlers[muxFrameHandlerCount++] = { frameType, handler };
    }
    // else: table exhausted -- silently dropped, see header comment.
}

bool addMuxResyncHandler(MuxResyncHandler handler) {
    if (muxResyncHandlerCount >= kMaxMuxResyncHandlers) return false;
    muxResyncHandlers[muxResyncHandlerCount++] = handler;
    return true;
}

void setMuxFrameBoundaryHandler(MuxFrameBoundaryHandler handler) {
    muxFrameBoundaryHandler = handler;
}

void MuxTransport::setFramedEnabled(bool enabled) {
    if (enabled == framedEnabled) return;
    framedEnabled = enabled;
    // Clean state on mode change so partial frames / accumulator residue
    // can't leak across the transition.
    rxHead = rxTail = 0;
    txAccLen = 0;
    txq.clear();
    rxDropped = 0;
    frameDecoderReset(decoderState);
}

size_t MuxTransport::write(uint8_t c) {
    if (!framedEnabled) {
        awaitFlowClear();
        return serial->write(c);
    }
    // Framed mode: accumulate; flush at newline or buffer fill.
    if (txAccLen >= kTxAccSize) {
        flushTxAcc();
    }
    txAcc[txAccLen++] = c;
    txLastByteMs = millis();
    if (c == '\n' || txAccLen >= kTxAccSize) {
        flushTxAcc();
    }
    return 1;
}

size_t MuxTransport::write(const uint8_t* buffer, size_t size) {
    if (!framedEnabled) {
        // Transparent path: matches SerialTransport's Phase 3 behavior.
        if (flowInPin < 0) {
            return serial->write(buffer, size);
        }
        writeSerialChunked(buffer, size);
        return size;
    }
    // Framed: route each byte through the accumulator so flush triggers
    // (newline / buffer fill) fire correctly mid-buffer.
    for (size_t i = 0; i < size; ++i) {
        write(buffer[i]);
    }
    return size;
}

int MuxTransport::available() {
    if (!framedEnabled) return serial->available();
    pumpInbound();
    return static_cast<int>(rxRingAvailable());
}

int MuxTransport::read() {
    if (!framedEnabled) return serial->read();
    pumpInbound();
    return rxRingPop();
}

int MuxTransport::peek() {
    if (!framedEnabled) return serial->peek();
    pumpInbound();
    return rxRingPeek();
}

void MuxTransport::flush() {
    if (framedEnabled && txAccLen > 0) {
        flushTxAcc();
    }
    // Everything queued goes out before flush() returns: the reboot paths
    // call this so their last words aren't left in RAM (#635).
    if (framedEnabled) drainTxQueueUntil(SIZE_MAX);
    serial->flush();
}

void MuxTransport::update() {
    if (!framedEnabled) return;
    // Full boundary service, not just a pump: also flushes a pong deferred
    // by a mid-frame pump and drains queued ELM327 response bytes. Without
    // the pong check here, a PING pumped during another pong's own write
    // would strand until the next text response (review finding on #263).
    serviceFrameBoundary();
    // Stall flush so a partial outbound chunk doesn't sit forever waiting
    // for a newline that never comes (e.g. a prompt with no trailing \n).
    if (txAccLen > 0 && (millis() - txLastByteMs) >= kTxStallMs) {
        flushTxAcc();
    }
    // Then move queued reply bytes on (#635). After the boundary service, so
    // a pong or an ELM327 reply goes ahead of a queued dump, not behind it.
    drainTxQueue();
    // Abandon a frame whose remaining bytes never came (#449). Only here,
    // not inside pumpInbound(): the gap is measured against the last byte
    // actually consumed, and a pump only runs while bytes are available.
    if (frameDecoderMidFrame(decoderState) &&
        (millis() - rxLastByteMs) >= kRxFrameGapMs) {
        frameDecoderReset(decoderState);
    }
}

void MuxTransport::pumpInbound() {
    // Guard: no-op when nested inside another pump (see header note) or in
    // transparent mode (awaitFlowClear is shared with the transparent path).
    if (pumping || !framedEnabled) return;
    pumping = true;
    while (serial->available()) {
        const int b = serial->read();
        if (b < 0) break;
        rxLastByteMs = millis();
        FrameFeedResult r = frameFeedByte(decoderState, static_cast<uint8_t>(b), decoderFrame);
        if (r == FRAME_READY) {
            handleFrame(decoderFrame);
        }
        // NEED_MORE / RESYNCING: continue silently. Bytes outside a frame
        // are protocol noise and intentionally dropped (the framer hunts
        // for the next 0xAA).
    }
    pumping = false;
}

void MuxTransport::handleFrame(const Frame& f) {
    switch (f.type) {
    case FRAME_TYPE_TEXT_CMD:
        for (uint16_t i = 0; i < f.len; ++i) {
            if (rxRingFull()) {
                // The CLI hasn't drained the previous frame(s) yet -- a bulk
                // write whose byte echo is blocking it. Count what we lose
                // (BUS SERIAL shows it) rather than pretend it can't happen.
                rxDropped += static_cast<uint32_t>(f.len - i);
                break;
            }
            rxRingPush(f.payload[i]);
        }
        break;
    case FRAME_TYPE_PING: {
        // A ping marks a (re)connection: invalidate every registered
        // resync cache (today: action + live-value) so the next tick
        // re-emits all slots, populating a late client's panel without
        // waiting on the heartbeat. Cache-only, safe mid-frame. A feature
        // that is compiled out simply never registered a handler here, so
        // this stays a no-op for it exactly as the direct no-op-stub calls
        // used to be (#411 item 4).
        notifyMuxResync();
        // Echo immediately so the nRF's auto-detect upgrades the link. If
        // this PING was pumped from inside a partially-written frame, defer
        // the echo to the next frame boundary -- injecting it mid-frame
        // would corrupt both frames at the nRF's decoder.
        if (frameOnWire()) {
            pongPending = true;
            break;
        }
        uint8_t pong[FRAME_HEADER_BYTES + 1];
        const size_t n = frameEncode(FRAME_TYPE_PING, nullptr, 0, pong);
        if (n > 0) writeSerialChunked(pong, n);
        break;
    }
    case FRAME_TYPE_RELAY:
        // Webapp-initiated Action write (frame value 0x05; legacy name):
        // dispatch to whoever registered for it (today: ActionBroadcaster,
        // which applies the manual-toggle command and emits a confirmation
        // notify on the next tick). When the control engine is disabled
        // nothing registers for FRAME_TYPE_RELAY, so this is a no-op --
        // same behaviour as the direct no-op-stub call it replaces (#411
        // item 4).
        dispatchMuxFrameHandler(FRAME_TYPE_RELAY, f.payload, f.len, *this);
        break;
    case FRAME_TYPE_HM10:
        // ELM327 client traffic (e.g. Torque over a concurrent BLE central):
        // dispatched to whoever registered (main.cpp: Elm327Framed, which runs
        // the AT/OBD parser and answers in 0x30 frame(s) on this transport;
        // a no-op stub when INCLUDE_ELM327 is off). That handler is also the
        // gate while RealDash holds BLE (#612 2c): admission keeps
        // ELM327-on-BLE stopped then, and the bytes are dropped (#616).
        dispatchMuxFrameHandler(FRAME_TYPE_HM10, f.payload, f.len, *this);
        break;
    default:
        // Status/Alarm/OTA/etc are MCU-originated; clients don't send them.
        break;
    }
}

void MuxTransport::flushTxAcc() {
    if (txAccLen == 0) return;
    uint8_t frame[FRAME_HEADER_BYTES + kTxAccSize + 1];
    const size_t n = frameEncode(FRAME_TYPE_TEXT_RESP,
                                 txAcc,
                                 static_cast<uint16_t>(txAccLen),
                                 frame);
    txAccLen = 0;
    if (n > 0 && txq.enabled()) {
        // Queued, not written (#635). When there's no room, wait for some as
        // the old in-place write did, then queue.
        if (!txq.fits(n)) {
            ++txqBlocked;
            drainTxQueueUntil(n);
        }
        if (txq.push(frame, n)) {
            drainTxQueue();   // start it now if the wire is idle
            return;
        }
        // Still no room (a frame bigger than the whole queue): in place
    }
    if (n > 0) {
        writeSerialChunked(frame, n);
    }
    // Frame boundary: during a bulk response this is the interleave point
    // where a concurrent ELM327 client's traffic gets onto the wire between
    // our text frames (#263).
    serviceFrameBoundary();
}

void MuxTransport::serviceFrameBoundary() {
    // Nothing to defer to (or pump from) outside framed mode; also skip when
    // reached from inside a pump (flushTxAcc isn't called there today, but
    // keep the invariant cheap and explicit).
    if (!framedEnabled || pumping || frameOnWire()) return;
    if (pongPending) {
        pongPending = false;
        uint8_t pong[FRAME_HEADER_BYTES + 1];
        const size_t n = frameEncode(FRAME_TYPE_PING, nullptr, 0, pong);
        if (n > 0) writeSerialChunked(pong, n);
    }
    // Let a channel send a reply a mid-frame pump had to queue (ELM327,
    // registered by main.cpp), then parse whatever arrived while the last
    // frame was being written.
    if (muxFrameBoundaryHandler) muxFrameBoundaryHandler(*this);
    pumpInbound();
}

bool MuxTransport::sendFrame(uint8_t type, const uint8_t* payload, uint16_t len) {
    if (!framedEnabled) return false;
    if (len > FRAME_MAX_PAYLOAD) return false;

    uint8_t frame[FRAME_MAX_BYTES];
    const size_t n = frameEncode(type, payload, len, frame);
    if (n == 0) return false;

    // Refuse while another frame is partially on the wire (a pump from
    // inside writeSerialChunked can land here): a frame injected mid-frame
    // corrupts both. Caller retries at the next frame boundary.
    if (frameOnWire()) return false;

    // Atomic check: enough TX buffer space AND flow-control gate open.
    // Refuse rather than block — caller retries on next tick. A frame larger
    // than the port's whole TX buffer (64 B on Teensy 4's Serial1) can never
    // pass this, so callers must keep frames small: see elm327_framed.cpp's
    // kMaxElmFramePayload, which this wedged at ~60 B.
    if (static_cast<size_t>(serial->availableForWrite()) < n) return false;
    if (flowInPin >= 0 && digitalRead(flowInPin) == HIGH) return false;

    // Capacity verified — commit. Bypass writeSerialChunked's awaitFlowClear
    // loop (the gate was just confirmed open) to keep the call truly non-
    // blocking; if the peer asserts mid-write, the bytes are already queued
    // in Serial's TX buffer and the hardware handles draining at its pace.
    serial->write(frame, n);
    return true;
}

bool MuxTransport::sendFramePair(uint8_t type1, const uint8_t* payload1, uint16_t len1,
                                 uint8_t type2, const uint8_t* payload2, uint16_t len2) {
    if (!framedEnabled) return false;
    if (len1 > FRAME_MAX_PAYLOAD || len2 > FRAME_MAX_PAYLOAD) return false;

    // Two stack frames: 2 x FRAME_MAX_BYTES. Only the status broadcaster calls
    // this, from loop() — the same depth sendFrame() already runs at.
    uint8_t f1[FRAME_MAX_BYTES];
    uint8_t f2[FRAME_MAX_BYTES];
    const size_t n1 = frameEncode(type1, payload1, len1, f1);
    const size_t n2 = frameEncode(type2, payload2, len2, f2);
    if (n1 == 0 || n2 == 0) return false;

    if (frameOnWire()) return false;   // see sendFrame()
    if (static_cast<size_t>(serial->availableForWrite()) < n1 + n2) return false;
    if (flowInPin >= 0 && digitalRead(flowInPin) == HIGH) return false;

    serial->write(f1, n1);
    serial->write(f2, n2);
    return true;
}

void MuxTransport::drainTxQueue() {
    // Inside writeSerialChunked (a pump from its loop can land here) the
    // port is mid-frame: leave the queue alone until it's done.
    if (writingFrame) return;
    // Nothing queued (or no queue, as on the mega2560): no pin or UART reads
    if (txq.empty()) return;
    for (;;) {
        if (flowInPin >= 0 && digitalRead(flowInPin) == HIGH) return;
        const int room = serial->availableForWrite();
        if (room <= 0) return;
        const uint8_t* p = nullptr;
        size_t n = txq.front(&p);
        if (n == 0) return;
        // Same chunking as writeSerialChunked under flow control: the gate
        // is re-read every kFlowChunkBytes
        if (flowInPin >= 0 && n > kFlowChunkBytes) n = kFlowChunkBytes;
        if (n > static_cast<size_t>(room)) n = static_cast<size_t>(room);
        const size_t w = serial->write(p, n);
        if (w == 0) return;
        txq.consume(w);
        // One frame per call at most: stopping at its end leaves the port
        // free for this loop's broadcasters (status, alarms, live values),
        // which a dump would otherwise starve for its whole length.
        if (!txq.midFrame()) return;
    }
}

void MuxTransport::drainTxQueueUntil(size_t need) {
    // The old in-place write's wait, kept for a full queue and for flush():
    // feed the watchdog, parse what arrives, and let a deferred pong or ELM327
    // reply out between frames (#263).
    // Reached while a frame is being written in place (something printed from
    // a pump inside writeSerialChunked), nothing here can move: the drain,
    // the boundary service and the pump all wait for that frame. Return, and
    // the caller writes in place as before #635, rather than spin forever
    // with the watchdog fed (review finding on #702).
    if (writingFrame) return;
    while (!txq.empty() && (need == SIZE_MAX || !txq.fits(need))) {
        drainTxQueue();
        watchdogReset();
        if (!txq.midFrame()) serviceFrameBoundary();
        else pumpInbound();
        yield();
    }
}

void MuxTransport::writeSerialChunked(const uint8_t* data, size_t len) {
    if (flowInPin < 0) {
        serial->write(data, len);
        return;
    }
    // Phase 3 flow control: break into small chunks, re-check the gate
    // between each so a peer can throttle us partway through a long
    // response. writingFrame marks the whole span so anything a mid-write
    // pump tries to emit (sendFrame, PING pong) is deferred to the next
    // frame boundary instead of being injected into this frame's bytes.
    // Save/restore (rather than set/clear) so a nested call can't clear an
    // outer frame's in-progress marker.
    const bool outerFrame = writingFrame;
    writingFrame = true;
    size_t written = 0;
    while (written < len) {
        // Service inbound between chunks even when the gate stays open: a
        // long dump otherwise monopolizes the loop and a concurrent ELM327
        // client's requests sit unparsed until it finishes (#263). Guarded
        // no-op when this write is itself happening inside a pump.
        pumpInbound();
        awaitFlowClear();
        const size_t remaining = len - written;
        const size_t chunk = remaining < kFlowChunkBytes
                                 ? remaining : kFlowChunkBytes;
        const size_t w = serial->write(data + written, chunk);
        if (w == 0) break;
        written += w;
    }
    writingFrame = outerFrame;
}

#endif // INCLUDE_FRAMED_TRANSPORT
