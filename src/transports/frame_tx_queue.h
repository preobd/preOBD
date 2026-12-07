/*
 * frame_tx_queue.h - Encoded frames waiting for the framed UART (#635)
 *
 * A console reply used to be written to the nRF link inside the command that
 * printed it, so loop() stopped until the last byte had left at BLE speed:
 * SYSTEM DUMP JSON held every output (CAN layouts, the OBD responder, the SD
 * log) for about 2.2 s. The mux now encodes each text frame into this queue
 * and returns; MuxTransport::update() drains it a little each loop.
 *
 * Whole frames go in (push refuses one that does not fit), bytes come out in
 * whatever amounts the UART takes, and midFrame() says whether the frame at
 * the front is partly on the wire: while it is, nothing else may write to the
 * port or the nRF's decoder sees two frames spliced together.
 *
 * Pure (no Arduino): the native test drives it directly. The buffer is the
 * caller's, so the board decides its size and where it lives (main.cpp puts
 * it in RAM2 on Teensy 4).
 */

#ifndef FRAME_TX_QUEUE_H
#define FRAME_TX_QUEUE_H

#include <stddef.h>
#include <stdint.h>

class FrameTxQueue {
public:
    // Each frame costs its length plus this much bookkeeping.
    static constexpr size_t kPerFrameOverhead = 2;

    // Zero capacity (or no buffer) leaves the queue off: push() refuses
    // everything and the caller writes directly, as before #635.
    void attach(uint8_t* buffer, size_t capacity);
    bool enabled() const { return cap_ > 0; }
    void clear();

    // Queue one whole encoded frame, or nothing (false: no room, or off).
    bool push(const uint8_t* frame, size_t len);
    bool fits(size_t len) const { return enabled() && held() + len + kPerFrameOverhead <= cap_; }

    bool empty() const { return used_ == 0 && headLeft_ == 0; }
    // The front frame has had some, not all, of its bytes taken.
    bool midFrame() const { return headLeft_ > 0 && headLeft_ < headTotal_; }

    // The next bytes to write: contiguous, and never past the end of the
    // front frame. Returns 0 when empty. consume() takes what was written.
    size_t front(const uint8_t** data);
    void consume(size_t n);

    // Most bytes ever held at once (frames plus overhead), for BUS SERIAL.
    size_t peak() const { return peak_; }

private:
    uint8_t* buf_ = nullptr;
    size_t cap_ = 0;
    size_t head_ = 0;       // read index
    size_t used_ = 0;       // bytes of the frames behind the front one (with their overhead)
    size_t headLeft_ = 0;   // bytes of the front frame not yet taken
    size_t headTotal_ = 0;  // that frame's length
    size_t peak_ = 0;

    size_t held() const { return used_ + headLeft_; }
    void putByte(size_t at, uint8_t b) { buf_[at % cap_] = b; }
};

#endif // FRAME_TX_QUEUE_H
