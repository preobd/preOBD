#include "frame_tx_queue.h"

void FrameTxQueue::attach(uint8_t* buffer, size_t capacity) {
    buf_ = buffer;
    cap_ = buffer ? capacity : 0;
    peak_ = 0;
    clear();
}

void FrameTxQueue::clear() {
    head_ = used_ = headLeft_ = headTotal_ = 0;
}

bool FrameTxQueue::push(const uint8_t* frame, size_t len) {
    if (len == 0 || len > 0xFFFF || !fits(len)) return false;
    size_t at = head_ + held();
    putByte(at++, static_cast<uint8_t>(len & 0xFF));
    putByte(at++, static_cast<uint8_t>(len >> 8));
    for (size_t i = 0; i < len; ++i) putByte(at++, frame[i]);
    used_ += len + kPerFrameOverhead;
    if (held() > peak_) peak_ = held();
    return true;
}

size_t FrameTxQueue::front(const uint8_t** data) {
    if (headLeft_ == 0) {
        if (used_ < kPerFrameOverhead) return 0;
        const size_t lo = buf_[head_];
        const size_t hi = buf_[(head_ + 1) % cap_];
        head_ = (head_ + kPerFrameOverhead) % cap_;
        used_ -= kPerFrameOverhead;
        headLeft_ = headTotal_ = lo | (hi << 8);
        used_ -= headLeft_;   // the front frame's bytes are counted by headLeft_ now
    }
    const size_t toEnd = cap_ - head_;
    *data = buf_ + head_;
    return headLeft_ < toEnd ? headLeft_ : toEnd;
}

void FrameTxQueue::consume(size_t n) {
    if (n > headLeft_) n = headLeft_;
    head_ = (head_ + n) % cap_;
    headLeft_ -= n;
    if (headLeft_ == 0) headTotal_ = 0;
}
