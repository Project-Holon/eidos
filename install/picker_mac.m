/*
 * install/picker_mac.m -- NSOpenPanel for install/picker.c, compiled only
 * on macOS (CMakeLists.txt enables Objective-C there and nowhere else).
 *
 * Why Objective-C: AppKit has no C interface, and calling it through the
 * Objective-C runtime from C (objc_msgSend casts) is longer and less safe
 * than these few lines.  Written without ARC, so it builds with the
 * compiler's defaults.
 *
 * When the app is sandboxed, the path of a file the player chose in the
 * panel stays readable for the life of the process (the
 * com.apple.security.files.user-selected.read-only entitlement), which is
 * all the installer needs: it reads the ROM once.  The panel is not
 * restricted to .nds (dumps arrive with other extensions).
 */

#import <Cocoa/Cocoa.h>

#include <string.h>

#include "picker.h"

int bw_pick_rom_mac(void *parent, const char *title, char *out, size_t n);

int bw_pick_rom_mac(void *parent, const char *title, char *out, size_t n)
{
    int rc = BW_PICK_CANCELLED;

    @autoreleasepool {
        NSOpenPanel *panel = [NSOpenPanel openPanel];
        NSModalResponse r;

        [panel setCanChooseFiles:YES];
        [panel setCanChooseDirectories:NO];
        [panel setAllowsMultipleSelection:NO];
        [panel setMessage:[NSString stringWithUTF8String:title]];
        r = [panel runModal];
        if (r == NSModalResponseOK && [[panel URLs] count] > 0) {
            const char *p = [[[panel URLs] objectAtIndex:0] fileSystemRepresentation];
            size_t len = p != NULL ? strlen(p) : 0;
            if (len > 0 && len < n) {
                memcpy(out, p, len + 1);
                rc = BW_PICK_OK;
            } else {
                rc = BW_PICK_UNAVAILABLE;
            }
        }
        if (parent != NULL) {
            [(NSWindow *)parent makeKeyAndOrderFront:nil];
        }
    }
    return rc;
}

/*
 * The SAVES window's panels (install/picker.h, bw_pick_save): NSOpenPanel
 * for a save to import, NSSavePanel for an export with `name` offered.  The
 * export's path is written by the caller as a new file, so the panel's own
 * "replace?" question is left to it: the caller refuses a name that is
 * taken.  A sandboxed app needs the user-selected read-write entitlement
 * for the export.
 */
int bw_pick_save_mac(void *parent, int what, const char *title, const char *name, char *out, size_t n);

int bw_pick_save_mac(void *parent, int what, const char *title, const char *name, char *out, size_t n)
{
    int rc = BW_PICK_CANCELLED;

    @autoreleasepool {
        NSURL *url = nil;
        NSModalResponse r;

        if (what == BW_PICK_SAVE_EXPORT) {
            NSSavePanel *panel = [NSSavePanel savePanel];

            [panel setMessage:[NSString stringWithUTF8String:title]];
            [panel setNameFieldStringValue:[NSString stringWithUTF8String:name != NULL ? name : "save.sav"]];
            [panel setCanCreateDirectories:YES];
            r = [panel runModal];
            if (r == NSModalResponseOK) {
                url = [panel URL];
            }
        } else {
            NSOpenPanel *panel = [NSOpenPanel openPanel];

            [panel setCanChooseFiles:YES];
            [panel setCanChooseDirectories:NO];
            [panel setAllowsMultipleSelection:NO];
            [panel setMessage:[NSString stringWithUTF8String:title]];
            r = [panel runModal];
            if (r == NSModalResponseOK && [[panel URLs] count] > 0) {
                url = [[panel URLs] objectAtIndex:0];
            }
        }
        if (url != nil) {
            const char *p = [url fileSystemRepresentation];
            size_t len = p != NULL ? strlen(p) : 0;

            if (len > 0 && len < n) {
                memcpy(out, p, len + 1);
                rc = BW_PICK_OK;
            } else {
                rc = BW_PICK_UNAVAILABLE;
            }
        }
        if (parent != NULL) {
            [(NSWindow *)parent makeKeyAndOrderFront:nil];
        }
    }
    return rc;
}
