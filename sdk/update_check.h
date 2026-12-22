/*
 * sdk/update_check.h -- whether a newer eidos is out, for a game no launcher
 * manages (docs/distribution.md, "New versions").  The launcher updates its
 * own game and asks nothing here.
 */

#ifndef BW_PORT_UPDATE_CHECK_H
#define BW_PORT_UPDATE_CHECK_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The latest release's own version file (the launcher's updater reads the
 * same one), and the page a player gets the new version from. */
#define BW_UPDATE_INFO_URL "https://github.com/Project-Holon/eidos/releases/latest/download/latest.json"
#define BW_UPDATE_PAGE_URL "https://github.com/Project-Holon/eidos/releases/latest"
#define BW_UPDATE_PAGE_SHORT "github.com/Project-Holon/eidos/releases"

/* Ask once a run, on a thread of its own.  With no answer nothing is
 * shown.  (A development build asks too, as the release it follows.) */
void bw_update_check_start(void);

/* The newer version ("0.3.0"), or NULL: none, not known yet, no answer. */
const char *bw_update_available(void);

/* The version in the release's file, when it is newer than `mine`: 1 with
 * it in `out`; 0 when it is not newer, or either is not x.y.z in digits. */
int bw_update_read(const char *json, const char *mine, char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_UPDATE_CHECK_H */
