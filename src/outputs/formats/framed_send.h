// framed_send.h -- the narrow send hook the framed formats (ELM327 and
// RealDash over the nRF link) use instead of reaching into transports/
// (ARCHITECTURE.md §14.10, #616). main.cpp supplies it: the function sends one
// frame of `type` on the framed link `link` and returns false while the link
// back-pressures (the frame is then retried later, whole). Nothing here names
// a transport type.
#ifndef FRAMED_SEND_H
#define FRAMED_SEND_H

#include <stdint.h>

typedef bool (*FramedSend)(void* link, uint8_t type, const uint8_t* payload, uint16_t len);

#endif // FRAMED_SEND_H
