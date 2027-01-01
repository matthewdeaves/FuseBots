/* pam.h -- RGBA pictures in PAM files, for the small art tools. */
#ifndef PAM_H
#define PAM_H

typedef struct {
    int w, h;
    unsigned char *px;          /* RGBA */
} Pam;

void Pam_Read(Pam *p, const char *path);        /* or say what is wrong and stop */
void Pam_Write(const Pam *p, const char *path);
void Pam_Dot(Pam *p, int x, int y, unsigned long rgb);   /* solid; nothing outside the picture */

#endif
