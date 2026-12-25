/* The firmware's name on the start-up screen, in the menu's Firmware row and in HELLO_ACK: the release name
 * tools/release-version.sh writes into pmr171_release.h, or, in a build with no release set ("dev"), "dev-"
 * and the fork's commit from the Makefile (plain "dev" when the build had no git at hand). The unknown-board test
 * image (-DPMR171_TEST_UNKNOWN_BOARD) never takes a release's name: "unknown-board-" and the commit. */
#ifndef PMR171_VERSION_H
#define PMR171_VERSION_H
#ifdef PMR171_BOARD
#include <string.h>
#include "pmr171_release.h"
#ifndef PMR171_FORK_COMMIT
#define PMR171_FORK_COMMIT ""
#endif
static inline const char *Pmr171_FirmwareName(void)
{
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    _Static_assert(sizeof(PMR171_RELEASE_NAME) == sizeof("dev"), "the V/UHF bench image is never a release");
    return PMR171_FORK_COMMIT[0] ? "V/UHF bench " PMR171_FORK_COMMIT : "V/UHF bench";
#endif
#ifdef PMR171_TEST_UNKNOWN_BOARD
    return PMR171_FORK_COMMIT[0] ? "unknown-board-" PMR171_FORK_COMMIT : "unknown-board-test";
#endif
    if (strcmp(PMR171_RELEASE_NAME, "dev") != 0 || !PMR171_FORK_COMMIT[0]) { return PMR171_RELEASE_NAME; }
    return "dev-" PMR171_FORK_COMMIT;
}
#endif
#endif
