/*
 * engine/boot/scripted_net.c -- the network's checks a run does by itself when a switch asks: a multiplayer or a Link
 * session (docs/test-switches.md).  Nothing here runs without its switch.
 */

#include "boot.h"

/* A scripted multiplayer run for the port's own checks:
 * EIDOS_MP_TEST=host:<file> hosts at frame 300, writes the code to the
 * file and starts as soon as the lobby is ready; EIDOS_MP_TEST=join:<file>
 * joins with the code in the file. */
static void mp_test_step(BootRun *run)
{
    static int mp_test_done, mp_test_started;
    static BootSwitch mp_test, mp_test_at, stay;
    const char *t = boot_switch(&mp_test, "EIDOS_MP_TEST");
    u64 n = eidos_frame_count(&run->loop);

    const char *at = boot_switch(&mp_test_at, "EIDOS_MP_TEST_AT");

    if (t != NULL && !mp_test_done &&
        n >= (at != NULL ? (u64)strtoul(at, NULL, 10) : 300u)) {
        char code[40];
        FILE *f;

        if (strncmp(t, "host:", 5) == 0) {
            const int rc = bw_mp_host(code, sizeof code);

            printf("eidos_boot: multiplayer test: host rc=%d %s\n", rc, rc != 0 ? bw_mod_net_last_error() : code);
            fflush(stdout);
            if (rc == 0 && (f = fopen(t + 5, "wb")) != NULL) {
                fputs(code, f);
                fclose(f);
            }
            mp_test_done = 1;
        } else if (strncmp(t, "join:", 5) == 0 &&
                   (f = fopen(t + 5, "rb")) != NULL) {
            if (fgets(code, sizeof code, f) != NULL) {
                const int rc = bw_mp_join(code);

                printf("eidos_boot: multiplayer test: join rc=%d %s\n", rc, rc != 0 ? bw_mod_net_last_error() : code);
                fflush(stdout);
            }
            fclose(f);
            mp_test_done = 1;
        }
    }
    /* EIDOS_MP_TEST_LOBBY=1: nobody presses Start, the lobby stays */
    if (t != NULL && mp_test_done && !mp_test_started && boot_switch(&stay, "EIDOS_MP_TEST_LOBBY") == NULL && bw_mp_is_host() &&
        bw_mp_state() == BW_MP_LOBBY && bw_mp_start_blocker()[0] == '\0') {
        mp_test_started = 1;
        printf("eidos_boot: multiplayer test: the host starts\n");
        fflush(stdout);
        (void)bw_mp_start();
    }
    {
        /* EIDOS_MP_TEST_LEAVE_AT=<frame>: the multiplayer menu's Leave at that frame, in the game */
        static int left;
        static BootSwitch leave_at;
        const char *la = boot_switch(&leave_at, "EIDOS_MP_TEST_LEAVE_AT");

        if (la != NULL && !left && n >= (u64)strtoul(la, NULL, 10)) {
            left = 1;
            printf("eidos_boot: multiplayer test: Leave (state %d)\n", (int)bw_mp_state());
            fflush(stdout);
            bw_port_session_leave();
        }
    }
    {
        /* EIDOS_MP_TEST_AGAIN_AT=<frame>: hosts or joins once more from that frame on, after a Leave */
        static int again;
        static BootSwitch again_at;
        const char *aa = boot_switch(&again_at, "EIDOS_MP_TEST_AGAIN_AT");

        if (aa != NULL && !again && n >= (u64)strtoul(aa, NULL, 10) &&
            (bw_mp_state() == BW_MP_OFF || bw_mp_state() == BW_MP_ENDED)) {
            again = 1;
            mp_test_done = mp_test_started = 0;
        }
    }
}

/* A scripted Link run (sdk/link.h): EIDOS_LINK_TEST=host:<file> hosts a
 * Link session at frame EIDOS_LINK_TEST_AT (default 300) and writes the
 * code to the file; EIDOS_LINK_TEST=join:<file> waits for the file and
 * joins with its code.  EIDOS_LINK_LOG=1 prints the radio's state each
 * second. */
static void link_test_step(BootRun *run)
{
    static int link_test_done;
    static u64 link_log_at;
    static BootSwitch link_test, link_test_at, link_log;
    const char *t = boot_switch(&link_test, "EIDOS_LINK_TEST");
    const char *at = boot_switch(&link_test_at, "EIDOS_LINK_TEST_AT");
    u64 n = eidos_frame_count(&run->loop);

    if (t != NULL && !link_test_done &&
        n >= (at != NULL ? (u64)strtoul(at, NULL, 10) : 300u)) {
        char code[40];
        FILE *f;

        if (strncmp(t, "host:", 5) == 0) {
            int rc = bw_link_host(code, sizeof code);

            printf("eidos_boot: link test: host rc=%d code=%s\n", rc, rc == 0 ? code : "-");
            if (rc == 0 && (f = fopen(t + 5, "wb")) != NULL) {
                fputs(code, f);
                fclose(f);
            }
            link_test_done = 1;
        } else if (strncmp(t, "join:", 5) == 0 &&
                   (f = fopen(t + 5, "rb")) != NULL) {
            if (fgets(code, sizeof code, f) != NULL) {
                int rc = bw_link_join(code);

                printf("eidos_boot: link test: join rc=%d\n", rc);
                link_test_done = 1;
            }
            fclose(f);
        }
        fflush(stdout);
    }
    if (boot_switch(&link_log, "EIDOS_LINK_LOG") != NULL && bw_link_state() == BW_LINK_OPEN &&
        n >= link_log_at) {
        BwWmInfo wi;

        bw_arm7_wm_info(&wi);
        printf("eidos_boot: link f%llu state=%u aid=%u children=%04x parents=%u sent=%u heard=%u\n",
               (unsigned long long)n, wi.state, wi.aid, wi.child_bitmap,
               wi.parents_heard, wi.sent, wi.heard);
        fflush(stdout);
        link_log_at = n + 60u;
    }
}

/* EIDOS_MP_TEST_START_HELD=1: a held host presses START when everyone is back (two seconds later). */
int boot_net_test_held(void)
{
    static int ready;
    static BootSwitch held;

    ready = boot_switch(&held, "EIDOS_MP_TEST_START_HELD") != NULL && bw_mp_is_host() && bw_mp_start_blocker()[0] == '\0' ? ready + 1 : 0;
    return ready == 120;
}

void boot_net_test_step(BootRun *run)
{
    mp_test_step(run);
    link_test_step(run);
}
