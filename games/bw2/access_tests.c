/*
 * games/bw2/access_tests.c -- the auto-walk's test tour in this game
 * (EIDOS_ACCESS_TOUR, engine/access/test/nav_tour.c).  Built in with
 * -DEIDOS_ACCESS_TESTS=ON only (access.cmake).
 */
void nav_tour_tick(void);
void acc_world_trace(void);

void acc_world_trace(void)
{
    nav_tour_tick();
}
