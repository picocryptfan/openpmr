/* Negative case for tools/check-pmr171-eeprom.sh check 2: an EEPROM writer whose name
 * is the tail of a longer symbol's. The linker stores "SerialEEPROM_Detect" only inside
 * "X_SerialEEPROM_Detect" (string tail sharing), so a search for the whole string misses
 * it; the check must find it through the symbol table and the debug info.
 * Built and checked by tools/build-uhsdr.sh firmware-pmr171. Never flashed. */
volatile int pmr171_tail_sink;
__attribute__((noinline)) void SerialEEPROM_Detect(void) { pmr171_tail_sink = 1; }
void X_SerialEEPROM_Detect(void) { SerialEEPROM_Detect(); pmr171_tail_sink = 2; }
