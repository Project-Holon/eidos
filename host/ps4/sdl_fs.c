/* host/ps4/sdl_fs.c -- SDL's folders on the PS4: the package is /app0, and
 * the program's own folder is /data/eidos. */
#include "SDL_internal.h"
#include "filesystem/SDL_sysfilesystem.h"

#include <errno.h>
#include <sys/stat.h>

char *SDL_SYS_GetBasePath(void)
{
    return SDL_strdup("/app0/");
}

char *SDL_SYS_GetPrefPath(const char *org, const char *app)
{
    (void)org;
    (void)app;
    (void)mkdir("/data/eidos", 0777);
    return SDL_strdup("/data/eidos/");
}

char *SDL_SYS_GetUserFolder(SDL_Folder folder)
{
    (void)folder;
    SDL_Unsupported();
    return NULL;
}

char *SDL_SYS_GetExeName(void)
{
    return SDL_strdup("eidos");
}

/* (SDL_Quit calls it on every Unix; there is no GTK here) */
void SDL_Gtk_Quit(void)
{
}
