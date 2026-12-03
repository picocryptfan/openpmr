/* panelsim: the fork's LCD layer, the whole file, built with one read added for the
 * covered-text check: the band open now (UiLcdHy28_BandBegin/End), so sim_main.c can record
 * what each print drew into it. No line of the fork's file changes. */
#include "../../../uhsdr/mchf-eclipse/drivers/ui/lcd/ui_lcd_hy28.c"

const uint16_t* Pmr171Sim_Band(uint16_t* y0, uint16_t* h);
/* the band's buffer (320 px a row from its first row), its first row and row count; NULL when none is open */
const uint16_t* Pmr171Sim_Band(uint16_t* y0, uint16_t* h)
{
    if (!pmr171_band.on)
    {
        return NULL;
    }
    *y0 = pmr171_band.y0;
    *h = pmr171_band.h;
    return pmr171_band_buf;
}
