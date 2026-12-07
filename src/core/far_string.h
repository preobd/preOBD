/*
 * far_string.h — FTXT("..."): console text kept out of the board's scarce memory (#696)
 *
 * `F("...")` puts a string where the board keeps flash data, and on two of our
 * boards that is the wrong place for ~49 KB of console text:
 *
 *   - mega2560: every PROGMEM object is linked into the first 64 KB of flash,
 *     the only part near pgm_read_* (LPM) can reach, and that block was full
 *     (34 B free; help text was being cut to fit, #523, #693).
 *   - Teensy 4.x: F() is a bare cast, so the literal is ordinary .rodata, and
 *     the Teensy 4 linker script copies .rodata into RAM1 (DTCM), the memory
 *     the stack lives in.
 *
 * FTXT() is for strings printed through `msg` (MessageStream::print/println):
 *
 *   - AVR: the literal goes in `.farstr` (a mergeable string section, like
 *     boards/avr_pstr_merge.h), which boards/mega2560/farstr.ld places after
 *     all code, above 64 KB. FTXT() yields a FarStr holding the 32-bit address
 *     (pgm_get_far_address), and MessageStream reads it with
 *     pgm_read_byte_far (ELPM).
 *   - Teensy 4.x: the literal goes in PROGMEM, which there is real flash read
 *     through an ordinary pointer, so FTXT() is a plain __FlashStringHelper*.
 *   - Everything else (Teensy 3.x, ESP32, STM32): FTXT() is F(); their .rodata
 *     is already memory-mapped flash.
 *
 * Use FTXT() only as the argument of msg.<plane>.print()/println(). On AVR the
 * result is not a __FlashStringHelper*, so a string handed to anything else
 * (a helper taking __FlashStringHelper*, strcmp_P, a ternary mixed with F())
 * stays F(); the compiler refuses the mix. tools/check_far_strings.py keeps
 * printed console text on FTXT().
 *
 * The AVR limits of avr_pstr_merge.h apply here too: in a function template
 * GCC drops the section (the string lands in RAM, and the guard fails the
 * build), and in an inline function a TU mixing it with an ordinary string in
 * the same section fails to compile. Keep FTXT() in ordinary .cpp functions.
 */
#pragma once

#include <Arduino.h>

#if defined(__AVR__)

#include <avr/pgmspace.h>

struct FarStr {
    uint_farptr_t addr;
};

#define FTXT(s) (__extension__({ \
    static const char __fs[] \
        __attribute__((section(".farstr,\"aMS\",@progbits,1 ;"))) = (s); \
    FarStr{pgm_get_far_address(__fs)}; }))

#elif defined(__IMXRT1062__)

#define FTXT(s) (reinterpret_cast<const __FlashStringHelper*>(PSTR(s)))

#else

#define FTXT(s) F(s)

#endif
