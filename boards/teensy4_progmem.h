// boards/teensy4_progmem.h — ArduinoJson PROGMEM tables get their own section (#621).
//
// Force-included (-include) by the Teensy 4 envs, before ArduinoJson is seen.
//
// Why: ArduinoJson's float tables (`factors`) are static locals of inline template
// functions, i.e. COMDAT objects, and Teensy 4's PROGMEM is the section `.progmem`.
// Our own PROGMEM data is ordinary (non-COMDAT) in the same section name. GCC 15
// (Teensy platform 6.0.0) refuses to mix the two in one section:
//   error: 'data' causes a section type conflict with 'factors' in section '.progmem'
// GCC 11 allowed it. ArduinoJson only defines this macro if it is not defined yet,
// so give its tables a section name of their own.
//
// Teensy 4 only: on framework 1.60 (platform 5.1.0) this section name is not
// collected into flash by the linker script and the tables would land in RAM1.
// Teensy 3.x and the other platforms do not need it.
#pragma once

#define ARDUINOJSON_DEFINE_PROGMEM_ARRAY(type, name, ...) \
    static type const name[] __attribute__((section(".progmem.arduinojson"))) = __VA_ARGS__;
