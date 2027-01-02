/*
 * tests/test_new_version.c -- which releases count as newer
 * (sdk/update_check.c), and that nothing shows before an answer.
 */

#include <string.h>

#include "port_test.h"
#include "update_check.h"

static const char *newer(const char *json, const char *mine)
{
    static char out[24];

    out[0] = '\0';
    return bw_update_read(json, mine, out, sizeof out) ? out : "";
}

int main(void)
{
    /* as the launcher's build writes it (latest.json) */
    static const char file[] = "{\n  \"version\": \"0.3.0\",\n  \"notes\": \"eidos launcher 0.3.0\"\n}";

    BW_CHECK_EQ("newer", strcmp(newer(file, "0.2.13"), "0.3.0"), 0);
    BW_CHECK_EQ("the same", strcmp(newer(file, "0.3.0"), ""), 0);
    BW_CHECK_EQ("older", strcmp(newer(file, "0.3.1"), ""), 0);
    BW_CHECK_EQ("older by the first part", strcmp(newer(file, "1.0.0"), ""), 0);
    BW_CHECK_EQ("by number, not by text", strcmp(newer("{\"version\":\"0.2.13\"}", "0.2.9"), "0.2.13"), 0);
    BW_CHECK_EQ("a development build", strcmp(newer(file, "0.2.13+abc"), ""), 0);
    BW_CHECK_EQ("a page that is no such file", strcmp(newer("<html>Not found</html>", "0.2.13"), ""), 0);
    BW_CHECK_EQ("no number", strcmp(newer("{\"version\": 3}", "0.2.13"), ""), 0);
    BW_CHECK_EQ("cut short", strcmp(newer("{\"version\": \"0.3", "0.2.13"), ""), 0);
    BW_CHECK_EQ("more than three parts", strcmp(newer("{\"version\": \"0.3.0.1\"}", "0.2.13"), ""), 0);
    BW_CHECK_EQ("before an answer", bw_update_available() == NULL, 1);
    BW_REPORT("test_new_version");
}
