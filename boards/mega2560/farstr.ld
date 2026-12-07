/* boards/mega2560/farstr.ld — FTXT() console text above 64 KB (#696, src/core/far_string.h)
 *
 * Augments (does not replace) the default avr6 script: INSERT puts .farstr
 * right after .text, past all code, where only far reads (ELPM) reach. Near
 * pgm_read_* data stays in .text's low block as before. .data's load image
 * goes after this in flash (`> data AT> text` takes the next free address).
 * scripts/avr_progmem_guard.py reads __farstr_start/__farstr_end.
 */
SECTIONS
{
  .farstr :
  {
    __farstr_start = .;
    *(.farstr*)
    __farstr_end = .;
  } > text
}
INSERT AFTER .text;
