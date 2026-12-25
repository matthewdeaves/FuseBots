/* SDL's clock counts milliseconds in 32 bits and begins anew after 49.7 days.
 * Ours goes on: the main loop asks whether it is past the last frame. */
#include "sdl_backend.h"
#include "test_util.h"

static Uint32 ms;

Uint32 SDL_GetTicks(void) { return ms; }

int main(void)
{
    long was, at;
    int i;

    ms = 500;
    CHECK_EQ(TickCount(), 30, "sixty a second, and from SDL's start");
    ms = 0xFFFFFFF0U;
    was = TickCount();
    CHECK(was == 257698036L || was == 257698037L, "after 49.7 days");
    ms = 0x10;
    at = TickCount();
    CHECK(at - was >= 1 && at - was <= 2, "two ticks on, not back at 0");
    for (i = 0; i < 1000; i++) {
        ms += 17;
        was = TickCount();
        CHECK(was - at >= 1 && was - at <= 2, "none lost, none twice");
        at = was;
    }
    return TEST_RESULT();
}
