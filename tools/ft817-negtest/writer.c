/* build-uhsdr.sh's ft817neg: an FT-817 driver's object with or without the EEPROM write guard. */
int Pmr171Cat_EeWrite(int, int, int);
unsigned short UiConfiguration_ReadInUse(unsigned short, unsigned short *);
unsigned short ConfigStorage_ReadVariable(unsigned short, unsigned short *);
unsigned short ConfigStorage_WriteVariable(unsigned short, unsigned short);
int ee(unsigned short a, unsigned short v)
{
    int r = 0;
#ifdef READ
    r += UiConfiguration_ReadInUse(a, &v);
#endif
#ifdef RAWREAD
    r += ConfigStorage_ReadVariable(a, &v);
#endif
#ifdef GUARD
    r += Pmr171Cat_EeWrite(a, v, 0);
#endif
#ifdef RAW
    r += ConfigStorage_WriteVariable(a, v);
#endif
    return r + a + v;
}
