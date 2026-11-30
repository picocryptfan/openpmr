/* Host tests for firmware/bandpull: the OUT-BAND-EN recall rule. */
#include <stdio.h>
#include "bandpull.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
    const uint32_t s = 7000000u, z = 300000u;   /* a 40 m band as UHSDR's table gives it */
    CHECK(bandpull_apply(7100000u, s, z, 1) == 7100000u, "inside kept");
    CHECK(bandpull_apply(6999999u, s, z, 1) == 7003000u, "below pulled");
    CHECK(bandpull_apply(7300001u, s, z, 1) == 7003000u, "above pulled");
    CHECK(bandpull_apply(14200000u, s, z, 1) == 7003000u, "another band pulled");
    CHECK(bandpull_apply(7000000u, s, z, 1) == 7000000u, "lower edge kept");
    CHECK(bandpull_apply(7300000u, s, z, 1) == 7300000u, "upper edge kept");
    CHECK(bandpull_apply(6999999u, s, z, 0) == 6999999u, "rule off: below kept");
    CHECK(bandpull_apply(7300001u, s, z, 0) == 7300001u, "rule off: above kept");
    CHECK(bandpull_apply(123u, 0u, 0u, 1) == 123u, "no edges: kept");
    CHECK(bandpull_apply(0u, 1000u, 2000u, 1) == 3000u, "band under 3 kHz wide: its top");
    printf("test_bandpull: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
