/*
 * sdk/boot/dwc_error.c -- the DWC library's last error (dwc_error.o, TwlDWC
 * libdwccommon), with the one record its functions share (sdk/boot/gx.c says
 * why sdk/boot/ exists).
 *
 * Why a shim.  dwc_error.o keeps one record at DS 0x02146AA4 ({ error,
 * errorCode }).  aletheia's dwc_error.c spells it three ways: the file-local
 * stDwcError, which DWCi_SetError writes, and the externs stDwcLastError and
 * g_02146AA4, which DWC_GetLastErrorEx and DWCi_IsError read.  On the DS the
 * three are one object at one address.  On a host the file-local one is an
 * object of its own, so an error that was set was never seen: a Wi-Fi feature
 * that cannot connect (there is no access point, and Nintendo's servers are
 * closed) went on into the login, and the game stopped in a function the port
 * does not have.  With one record the game shows its own connection error and
 * goes back.
 */

#include <stddef.h>

static struct {
    int error;
    int errorCode;
} s_error;

int  DWC_GetLastError(int *errorCode);
int  DWC_GetLastErrorEx(int *errorCode, int *errorType);
void DWC_ClearError(void);
int  DWCi_IsError(void);
void DWCi_SetError(int error, int errorCode);

/* DWC_GetLastError, 0x02059E18. */
int DWC_GetLastError(int *errorCode)
{
    if (errorCode != NULL) {
        *errorCode = s_error.errorCode;
    }
    return s_error.error;
}

/* DWC_GetLastErrorEx, 0x02059E38: the error with what the game must do about it. */
int DWC_GetLastErrorEx(int *errorCode, int *errorType)
{
    if (errorCode != NULL) {
        *errorCode = s_error.errorCode;
    }
    if (errorType != NULL) {
        switch (s_error.error) {
        case 2:
        case 3:
        case 4:
        case 5:
        case 8:
            *errorType = 6;
            break;
        case 6:
            *errorType = 3;
            break;
        case 22:
            *errorType = 2;
            break;
        case 7:
            *errorType = 4;
            break;
        case 10:
        case 11:
        case 12:
        case 21:
            *errorType = 1;
            break;
        case 1:
        case 9:
            *errorType = 7;
            break;
        case 13:
            *errorType = 5;
            break;
        case 14:
        case 16:
        case 18:
            *errorType = 6;
            break;
        case 15:
        case 17:
        case 19:
        case 20:
            *errorType = 2;
            break;
        default:
            *errorType = 0;
            break;
        }
    }
    return s_error.error;
}

/* DWC_ClearError, 0x02059F18: a fatal error (9) stands. */
void DWC_ClearError(void)
{
    if (s_error.error != 9) {
        s_error.error = 0;
        s_error.errorCode = 0;
    }
}

/* DWCi_IsError, 0x02059F38. */
int DWCi_IsError(void)
{
    return s_error.error != 0;
}

/* DWCi_SetError, 0x02059F54. */
void DWCi_SetError(int error, int errorCode)
{
    if (s_error.error != 9) {
        s_error.error = error;
        s_error.errorCode = errorCode;
    }
}
