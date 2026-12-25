/*
 * assets_sdl.c -- Find resource files for the SDL build.
 *
 * SDL_GetBasePath is Contents/Resources inside an app bundle and the
 * executable's directory otherwise, so the same lookup serves the OS X app,
 * a packaged folder and a build inside the source tree.
 */
#include "sdl_backend.h"
#include <stdio.h>
#include <stdlib.h>

static const char *const kRoots[] = {
    "",                 /* app bundle Resources */
    "resources/",       /* next to the binary */
    "../resources/",    /* build-sdl/ in the source tree */
    "../../resources/"
};

static int Exists(const char *path)
{
    SDL_RWops *rw = SDL_RWFromFile(path, "rb");
    if (rw == NULL) return 0;
    SDL_RWclose(rw);
    return 1;
}

/* Whether out can hold the path, and there is such a file. */
static int Found(char *out, size_t size, const char *base, const char *root,
                 const char *name)
{
    int n = snprintf(out, size, "%s%s%s", base, root, name);

    return n >= 0 && (size_t)n < size && Exists(out);
}

int Assets_Find(const char *name, char *out, size_t size)
{
    static char base[1024];
    static int haveBase = 0;
    const char *override = getenv("BT_RESOURCES");
    size_t i;

    if (override != NULL)
        return Found(out, size, override, "/", name) ? 0 : -1;
    if (!haveBase) {
        char *p = SDL_GetBasePath();
        /* too deep a folder for it: the one we were started in */
        if (p == NULL || SDL_strlcpy(base, p, sizeof(base)) >= sizeof(base))
            SDL_strlcpy(base, "./", sizeof(base));
        SDL_free(p);
        haveBase = 1;
    }
    for (i = 0; i < sizeof(kRoots) / sizeof(kRoots[0]); i++) {
        if (Found(out, size, base, kRoots[i], name)) return 0;
    }
    return -1;
}
