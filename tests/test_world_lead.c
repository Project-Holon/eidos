/*
 * tests/test_world_lead.c -- the tables of engine/access/world_lead.c: from the
 * state a Gym is in at its door, through every use of every machine in every
 * order, there is always a next step, and following the steps ends at the Leader,
 * and in the same way at the door out.
 */
#include "../engine/access/world_lead.c"

/* ---- what the tables do not need -------------------------------------- */

int acc_world_things(void) { return 0; }
const AccThing *acc_world_thing(int i) { (void)i; return NULL; }
void acc_world_step(const AccTile *from, int dir, int how, AccStep *out) { (void)from; (void)dir; (void)how; memset(out, 0, sizeof *out); }
int acc_path_reach(const AccSearch *s, const AccGoal *goal) { (void)s; (void)goal; return -1; }
int acc_world_ride(void) { return 0; }
const char *ui_tr(const char *en) { return en; }
void *wm_field(void) { return NULL; }
s32 wm_map_id(void) { return 0; }
void *wz_event_work(void) { return NULL; }
int wg_event_work(u32 id) { (void)id; return 0; }
u32 wg_words(int id, int n, int bytes) { (void)id; (void)n; (void)bytes; return 0; }
int wg_word(int id, int i) { (void)id; (void)i; return 0; }
int wg_cart_at(void) { return -1; }
int wl_shelf(const AccThing *t, unsigned script) { (void)t; (void)script; return 0; }
u32 wl_figure_key(int zone, int number) { (void)zone; return (u32)number; }
void wn_trainer_name(unsigned trainer, char *out, int cap) { (void)trainer; (void)cap; out[0] = 0; }
int wn_white(void) { return 0; }

static int g_failed;

/* The state at the door, and what can be reached from there. */
static const struct { const char *name; int zone; u32 state, from; } k_start[] = {
    { "Castelia", Z_CASTELIA, 0u, MASK(6) | MASK(7) },
    { "Nimbasa", Z_NIMBASA, 0u, MASK(0) },
    { "Driftveil", Z_DRIFTVEIL, 0u, MASK(0) | MASK(6) },
    { "Driftveil, Clay beaten", Z_DRIFTVEIL, NO_CONE, MASK(0) | MASK(6) | MASK(5) | MASK(11) },
    { "Mistralton", Z_MISTRALTON, 0u, MASK(0) },
    { "Icirrus", Z_ICIRRUS, 0u, MASK(0) },
    { "Opelucid", Z_OPELUCID, MASK(1) | MASK(2) | MASK(3) | MASK(4), MASK(D2_LEFT) },
};

static int step_from(const Gym *g, u32 state, u32 from, u32 end)
{
    int steps[USES], i;

    for (i = 0; i < USES; i++) {
        steps[i] = i < g->uses && (from & MASK(i)) != 0u ? 10 : -1;
    }
    return first_use(g, state, steps, end);
}

/* Follows the steps from there; how many, -1 when they end nowhere. */
static int follow(const Gym *g, u32 state, u32 from, u32 end)
{
    int n;

    for (n = 0; n < 60; n++) {
        int use;

        if ((from & end) != 0u) {
            return n;
        }
        use = step_from(g, state, from, end);
        if (use < 0 || g->after(state, use) == NEVER) {
            return -1;
        }
        state = g->after(state, use);
        from = g->from(state, use);
    }
    return -1;
}

int main(void)
{
    unsigned k;

    for (k = 0; k < sizeof k_start / sizeof k_start[0]; k++) {
        static u8 seen[STATES][USES];
        static struct { u16 state; u8 use; } queue[STATES * USES];
        const Gym *g = gym_of(k_start[k].zone);
        int head = 0, tail = 0, most = follow(g, k_start[k].state, k_start[k].from, LEADER), far = 0, i;

        memset(seen, 0, sizeof seen);
        printf("%s: %d steps from the door", k_start[k].name, most);
        if (most < 0) {
            g_failed++;
        }
        for (head = -1; head < tail; head++) {
            const u32 state = head < 0 ? k_start[k].state : queue[head].state;
            const u32 from = head < 0 ? k_start[k].from : g->from(state, queue[head].use);
            const int n = follow(g, state, from, LEADER), back = head < 0 ? 0 : follow(g, state, from, OUT);

            if (n < 0) {
                printf("\nFAIL: no way from state %x after use %d", (unsigned)state, head < 0 ? -1 : queue[head].use);
                g_failed++;
            }
            if (back < 0) {
                printf("\nFAIL: no way out from state %x after use %d", (unsigned)state, queue[head].use);
                g_failed++;
            }
            most = n > most ? n : most;
            far = back > far ? back : far;
            for (i = 0; i < g->uses; i++) {
                const u32 after = (from & MASK(i)) != 0u ? g->after(state, i) : NEVER;

                if (after != NEVER && !seen[after][i]) {
                    seen[after][i] = 1;
                    queue[tail].state = (u16)after;
                    queue[tail++].use = (u8)i;
                }
            }
        }
        printf(", at most %d from any of %d places a player can get to, and at most %d to the door\n", most, tail, far);
    }
    printf(g_failed != 0 ? "%d failed\n" : "all passed\n", g_failed);
    return g_failed != 0;
}
