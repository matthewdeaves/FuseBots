/*
 * macfile.c -- the Mac file formats our packages need and no standard tool
 * writes: MacBinary's bundle flag, Disk Copy 4.2, and a universal binary that
 * keeps its PowerPC part (Apple's lipo on a current Mac drops it silently).
 *
 *   macfile icon FILE.bin                  let the Finder show the icon
 *   macfile program FILE.bin TYPECREATOR   is it that program, and whole?
 *   macfile same A.bin B.bin               same type, creator and forks?
 *   macfile diskcopy RAW OUT.image NAME    an 800K floppy as Disk Copy 4.2
 *   macfile floppy RAW FILE.image          a data floppy, the same in both?
 *   macfile fuse OUT SLICE...              one program for many processors
 *   macfile slices FILE                    name, subtype and size of each
 *
 * Plain C for any computer: cc -o macfile tools/macfile.c
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char Byte;

typedef struct {
    Byte *at;
    size_t size;
} Bytes;

static void Die(const char *name, const char *why)
{
    fprintf(stderr, "macfile: %s: %s\n", name, why);
    exit(1);
}

static Bytes Load(const char *path)
{
    FILE *f = fopen(path, "rb");
    Bytes b;
    long size;

    if (f == NULL || fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0)
        Die(path, "cannot be read");
    rewind(f);
    b.size = (size_t)size;
    b.at = malloc(b.size + 1);
    if (b.at == NULL || fread(b.at, 1, b.size, f) != b.size)
        Die(path, "cannot be read");
    fclose(f);
    return b;
}

static FILE *Create(const char *path)
{
    FILE *f = fopen(path, "wb");

    if (f == NULL) Die(path, "cannot be written");
    return f;
}

static void Put(FILE *f, const void *from, size_t size, const char *path)
{
    if (size && fwrite(from, 1, size, f) != size) Die(path, "disk full?");
}

static void Close(FILE *f, const char *path)
{
    if (fclose(f) != 0) Die(path, "disk full?");
}

static unsigned long Get32(const Byte *p)
{
    return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16
        | (unsigned long)p[2] << 8 | p[3];
}

static void Set32(Byte *p, unsigned long v)
{
    p[0] = (Byte)(v >> 24);
    p[1] = (Byte)(v >> 16);
    p[2] = (Byte)(v >> 8);
    p[3] = (Byte)v;
}

/* ---- MacBinary ---- */

/* CRC-16/XMODEM, as over the first 124 bytes of a MacBinary II header. */
static unsigned int Crc16(const Byte *p, size_t n)
{
    unsigned int crc = 0;
    int i;

    while (n-- > 0) {
        crc ^= (unsigned int)*p++ << 8;
        for (i = 0; i < 8; i++)
            crc = (crc << 1 ^ (crc & 0x8000 ? 0x1021 : 0)) & 0xFFFF;
    }
    return crc;
}

/* A disk made off a Mac has no Desktop database, so the icon has to come from
 * the file: set hasBundle and clear hasBeenInited. Rez cannot. */
static int Icon(char **arg)
{
    Bytes b = Load(arg[0]);
    unsigned int crc;
    FILE *f;

    if (b.size < 128) Die(arg[0], "not MacBinary");
    b.at[73] = (Byte)((b.at[73] | 0x20) & ~0x01);
    crc = Crc16(b.at, 124);
    b.at[124] = (Byte)(crc >> 8);
    b.at[125] = (Byte)crc;
    f = Create(arg[0]);
    Put(f, b.at, b.size, arg[0]);
    Close(f, arg[0]);
    return 0;
}

typedef struct {
    Bytes file, data, resource;
} MacBinary;

static MacBinary Open(const char *path)
{
    MacBinary m;
    size_t start;

    m.file = Load(path);
    if (m.file.size < 128 || m.file.at[0] != 0 || m.file.at[74] != 0)
        Die(path, "not MacBinary");
    m.data.size = Get32(m.file.at + 83);
    m.resource.size = Get32(m.file.at + 87);
    start = 128 + (m.data.size + 127) / 128 * 128;
    if (m.data.size > m.file.size || m.resource.size > m.file.size
        || start + m.resource.size > m.file.size) Die(path, "cut short");
    m.data.at = m.file.at + 128;
    m.resource.at = m.file.at + start;
    return m;
}

static int Program(char **arg)
{
    if (strlen(arg[1]) != 8 || memcmp(Open(arg[0]).file.at + 65, arg[1], 8))
        Die(arg[0], "of another type or creator");
    return 0;
}

static int SameBytes(Bytes a, Bytes b)
{
    return a.size == b.size && memcmp(a.at, b.at, a.size) == 0;
}

static int Same(char **arg)
{
    MacBinary a = Open(arg[0]), b = Open(arg[1]);

    if (memcmp(a.file.at + 65, b.file.at + 65, 8) != 0
        || !SameBytes(a.data, b.data) || !SameBytes(a.resource, b.resource))
        Die(arg[1], "differs");
    return 0;
}

/* ---- Floppies ---- */

#define FLOPPY  819200UL
#define HEAD    84          /* of a Disk Copy 4.2 image */

static int DiskCopy(char **arg)
{
    Bytes raw = Load(arg[0]);
    Byte head[HEAD] = { 0 };
    unsigned long sum = 0;
    size_t i, len = strlen(arg[2]);
    FILE *f;

    if (raw.size != FLOPPY || len > 63)
        Die(arg[0], "needs an 800K disk and a short name");
    for (i = 0; i < raw.size; i += 2) {
        sum += (unsigned long)raw.at[i] << 8 | raw.at[i + 1];
        sum &= 0xFFFFFFFFUL;
        sum = sum >> 1 | (sum & 1) << 31;
    }
    head[0] = (Byte)len;
    memcpy(head + 1, arg[2], len);
    Set32(head + 64, FLOPPY);       /* then no tag data, and its checksum */
    Set32(head + 72, sum);
    head[80] = 1;                   /* 800K GCR */
    head[81] = 0x22;                /* Macintosh format */
    head[82] = 1;                   /* signature */
    f = Create(arg[1]);
    Put(f, head, HEAD, arg[1]);
    Put(f, raw.at, raw.size, arg[1]);
    Close(f, arg[1]);
    return 0;
}

/* Nothing of Apple's is on it: a startup disk has boot blocks. */
static int Floppy(char **arg)
{
    Bytes raw = Load(arg[0]), image = Load(arg[1]);
    size_t i;

    if (raw.size != FLOPPY || memcmp(raw.at + 1024, "BD", 2) != 0)
        Die(arg[0], "not an 800K HFS disk");
    for (i = 0; i < 1024; i++)
        if (raw.at[i]) Die(arg[0], "has boot blocks");
    if (image.size != HEAD + FLOPPY
        || memcmp(image.at + HEAD, raw.at, FLOPPY) != 0)
        Die(arg[1], "holds another disk");
    return 0;
}

/* ---- Universal binaries ---- */

#define FAT     0xCAFEBABEUL
#define MOST    8

/* In the order they go into the file, which old loaders have always met. */
static const struct {
    unsigned long cpu;
    const char *name;
    int align;                      /* a slice starts on this power of two */
} kCpu[] = {
    { 18, "ppc", 12 },
    { 7, "i386", 12 },
    { 0x01000007UL, "x86_64", 12 },
    { 0x0100000CUL, "arm64", 14 }   /* 16 KB pages */
};
#define CPUS ((int)(sizeof(kCpu) / sizeof(kCpu[0])))

typedef struct {
    int which;                      /* in kCpu */
    unsigned long sub;
    Bytes code;
} Slice;

static unsigned long Get32Swapped(const Byte *p)
{
    return (unsigned long)p[3] << 24 | (unsigned long)p[2] << 16
        | (unsigned long)p[1] << 8 | p[0];
}

/* A program for one processor, of either byte order. */
static Slice Thin(Bytes b, const char *path)
{
    unsigned long (*get)(const Byte *) = Get32;
    unsigned long cpu;
    Slice s;

    if (b.size < 12) Die(path, "not a Mach-O file");
    if (Get32Swapped(b.at) >> 1 == 0xFEEDFACEUL >> 1) get = Get32Swapped;
    else if (Get32(b.at) >> 1 != 0xFEEDFACEUL >> 1)
        Die(path, "not a Mach-O file");
    cpu = get(b.at + 4);
    s.sub = get(b.at + 8);
    s.code = b;
    for (s.which = 0; s.which < CPUS; s.which++)
        if (kCpu[s.which].cpu == cpu) return s;
    Die(path, "for an unknown processor");
    return s;
}

/* Adds the parts of a file to all[], by processor. */
static void Take(const char *path, Slice *all, int *count)
{
    Bytes b = Load(path);
    unsigned long n, i;

    if (b.size < 8 || Get32(b.at) != FAT) {
        if (*count >= MOST) Die(path, "too many parts");
        all[(*count)++] = Thin(b, path);
        return;
    }
    n = Get32(b.at + 4);
    if (n > MOST || 8 + 20 * n > b.size) Die(path, "has a bad header");
    for (i = 0; i < n; i++) {
        const Byte *head = b.at + 8 + 20 * i;
        Bytes part;
        Slice s;

        part.size = Get32(head + 12);
        if (Get32(head + 8) > b.size
            || part.size > b.size - Get32(head + 8)) Die(path, "cut short");
        part.at = b.at + Get32(head + 8);
        s = Thin(part, path);
        if (kCpu[s.which].cpu != Get32(head))
            Die(path, "a part is not what the header says");
        s.sub = Get32(head + 4);
        if (*count >= MOST) Die(path, "too many parts");
        all[(*count)++] = s;
    }
}

static void Show(const Slice *all, int count)
{
    int i;

    for (i = 0; i < count; i++)
        printf("%-7s %3lu %9lu\n", kCpu[all[i].which].name,
               all[i].sub & 0xFFFFFFUL, (unsigned long)all[i].code.size);
}

static int Slices(char **arg)
{
    Slice all[MOST];
    int count = 0;

    Take(arg[0], all, &count);
    Show(all, count);
    return 0;
}

static int ByCpu(const void *a, const void *b)
{
    return ((const Slice *)a)->which - ((const Slice *)b)->which;
}

static int Fuse(char **arg)
{
    static const Byte kNothing[1 << 14];
    Byte head[8 + 20 * MOST];
    Slice all[MOST];
    unsigned long at[MOST], pos;
    int count = 0, i;
    FILE *f;

    for (i = 1; arg[i] != NULL; i++) Take(arg[i], all, &count);
    qsort(all, (size_t)count, sizeof(all[0]), ByCpu);
    Set32(head, FAT);
    Set32(head + 4, (unsigned long)count);
    pos = 8 + 20 * (unsigned long)count;
    for (i = 0; i < count; i++) {
        unsigned long page = 1UL << kCpu[all[i].which].align;
        Byte *h = head + 8 + 20 * i;

        if (i > 0 && all[i].which == all[i - 1].which)
            Die(arg[0], "two parts for one processor");
        at[i] = (pos + page - 1) / page * page;
        Set32(h, kCpu[all[i].which].cpu);
        Set32(h + 4, all[i].sub);
        Set32(h + 8, at[i]);
        Set32(h + 12, (unsigned long)all[i].code.size);
        Set32(h + 16, (unsigned long)kCpu[all[i].which].align);
        pos = at[i] + (unsigned long)all[i].code.size;
    }
    f = Create(arg[0]);
    pos = 8 + 20 * (unsigned long)count;
    Put(f, head, pos, arg[0]);
    for (i = 0; i < count; i++) {
        Put(f, kNothing, at[i] - pos, arg[0]);
        Put(f, all[i].code.at, all[i].code.size, arg[0]);
        pos = at[i] + (unsigned long)all[i].code.size;
    }
    Close(f, arg[0]);
    Show(all, count);
    return 0;
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        int least, most;            /* arguments */
        int (*run)(char **arg);
    } kCommand[] = {
        { "icon", 1, 1, Icon },
        { "program", 2, 2, Program },
        { "same", 2, 2, Same },
        { "diskcopy", 3, 3, DiskCopy },
        { "floppy", 2, 2, Floppy },
        { "fuse", 2, 1 + MOST, Fuse },
        { "slices", 1, 1, Slices }
    };
    size_t i;

    for (i = 0; i < sizeof(kCommand) / sizeof(kCommand[0]); i++)
        if (argc >= 2 && strcmp(argv[1], kCommand[i].name) == 0
            && argc - 2 >= kCommand[i].least && argc - 2 <= kCommand[i].most)
            return kCommand[i].run(argv + 2);
    fprintf(stderr, "usage: macfile icon FILE | program FILE TYPECREATOR | "
            "same A B |\n  diskcopy RAW OUT NAME | floppy RAW IMAGE | "
            "fuse OUT SLICE... | slices FILE\n");
    return 2;
}
