/* pam.c -- RGBA pictures in PAM files. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pam.h"

void Pam_Read(Pam *p, const char *path)
{
    char line[128];
    int depth = 0;
    FILE *f = fopen(path, "rb");

    p->w = p->h = 0;
    while (f && fgets(line, sizeof(line), f) && strcmp(line, "ENDHDR\n")) {
        sscanf(line, "WIDTH %d", &p->w);
        sscanf(line, "HEIGHT %d", &p->h);
        sscanf(line, "DEPTH %d", &depth);
    }
    p->px = f && depth == 4 ? malloc(4L * p->w * p->h) : 0;
    if (!p->px || fread(p->px, 4, (size_t)p->w * p->h, f) != (size_t)p->w * p->h) {
        fprintf(stderr, "%s: not an RGBA PAM\n", path);
        exit(1);
    }
    fclose(f);
}

void Pam_Write(const Pam *p, const char *path)
{
    FILE *f = fopen(path, "wb");

    if (!f) {
        perror(path);
        exit(1);
    }
    fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n",
            p->w, p->h);
    fwrite(p->px, 4, (size_t)p->w * p->h, f);
    if (fclose(f)) {
        perror(path);
        exit(1);
    }
}

void Pam_Dot(Pam *p, int x, int y, unsigned long rgb)
{
    unsigned char *d = p->px + 4L * (y * p->w + x);

    if (x < 0 || y < 0 || x >= p->w || y >= p->h) return;
    d[0] = (unsigned char)(rgb >> 16);
    d[1] = (unsigned char)(rgb >> 8);
    d[2] = (unsigned char)rgb;
    d[3] = 255;
}
