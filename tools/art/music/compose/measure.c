/* measure.c -- see measure.h */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "measure.h"
#include "score.h"

#define BLOCK  4096
#define TWO_PI 6.283185307179586

static void Fourier(double *re, double *im, int n)
{
    int i, j = 0, k, m, half;

    for (i = 1; i < n; i++) {
        for (k = n >> 1; j & k; k >>= 1) j ^= k;
        j ^= k;
        if (i < j) {
            double t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (m = 2; m <= n; m <<= 1) {
        half = m >> 1;
        for (k = 0; k < half; k++) {
            const double c = cos(TWO_PI * k / m), s = -sin(TWO_PI * k / m);

            for (i = k; i < n; i += m) {
                const double a = re[i + half] * c - im[i + half] * s;
                const double b = re[i + half] * s + im[i + half] * c;

                re[i + half] = re[i] - a; im[i + half] = im[i] - b;
                re[i] += a; im[i] += b;
            }
        }
    }
}

/* The A curve as a factor of power. */
static double Ear(double f)
{
    const double f2 = f * f;
    const double r = 12194.0 * 12194.0 * f2 * f2
        / ((f2 + 20.6 * 20.6) * sqrt((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9))
           * (f2 + 12194.0 * 12194.0));

    return r * r * 1.5849;
}

/* One block's power: as heard, and in three bands. */
static double Block(const float *x, int n, double rate, double band[3])
{
    /* a short sound is one block, without a window, over its own length */
    const double whole = n < BLOCK ? BLOCK * (double)n : 0.375 * BLOCK * (double)BLOCK;
    double re[BLOCK], im[BLOCK], sum = 0;
    int i;

    for (i = 0; i < BLOCK; i++) {
        re[i] = i >= n ? 0 : x[i] * (n < BLOCK ? 1 : 0.5 - 0.5 * cos(TWO_PI * i / BLOCK));
        im[i] = 0;
    }
    Fourier(re, im, BLOCK);
    for (i = 1; i < BLOCK / 2; i++) {
        const double f = i * rate / BLOCK;
        const double p = 2 * (re[i] * re[i] + im[i] * im[i]) / whole;

        band[f < 300 ? 0 : f <= 6000 ? 1 : 2] += p;
        sum += p * Ear(f);
    }
    return sum;
}

static double Db(double power)
{
    return 10 * log10(power + 1e-12);
}

void Measure_Sound(Measure *m, const float *x, int n, double rate)
{
    double band[3] = { 0, 0, 0 }, all = 0, most = 0, total;
    const int span = (int)(0.4 * rate / (BLOCK / 2) + 0.5);
    double last[64] = { 0 };
    int i, blocks = 0;

    memset(m, 0, sizeof(*m));
    for (i = 0; i < n; i++) {
        if (fabs(x[i]) > m->peak) m->peak = fabs(x[i]);
        if (i && fabs(x[i] - x[i - 1]) > m->step) m->step = fabs(x[i] - x[i - 1]);
    }
    m->seam = fabs(x[0] - x[n - 1]);
    for (i = 0; i == 0 || i + BLOCK <= n; i += BLOCK / 2, blocks++) {
        const double p = Block(x + i, n - i, rate, band);
        double sum = 0;
        int k;

        all += p;
        last[blocks % (span > 0 ? span : 1)] = p;
        for (k = 0; k < span; k++) sum += last[k];
        k = blocks + 1 < span ? blocks + 1 : span > 0 ? span : 1;
        if (sum / k > most) most = sum / k;
    }
    total = band[0] + band[1] + band[2] + 1e-12;
    m->low = band[0] / total;
    m->part = band[1] / total;
    m->high = band[2] / total;
    m->loud = Db(all / blocks);
    m->most = Db(most);
}

/* How alike the sound is to itself, `lag` samples later. */
static double Alike(const float *x, int n, double lag)
{
    const int whole = (int)lag;
    const double part = lag - whole;
    double ab = 0, aa = 0, bb = 0;
    int i;

    for (i = 0; i + whole + 1 < n; i++) {
        const double b = x[i + whole] * (1 - part) + x[i + whole + 1] * part;

        ab += x[i] * b;
        aa += x[i] * (double)x[i];
        bb += b * b;
    }
    return aa * bb > 0 ? ab / sqrt(aa * bb) : 0;
}

/* The best lag of several periods within 60 cents of the pitch asked for: the
 * more periods, the finer. */
double Measure_Pitch(const float *x, int n, double rate, double hz)
{
    const double period = rate / hz;
    static const double kCents[3][2] = { { 60, 4 }, { 4, 0.5 }, { 0.5, 0.1 } };
    int periods = (int)(0.5 * n / period), i;
    double best = 0, at = 0, middle = 0, cents, next = 0;

    if (periods < 1) return 0;
    if (periods > 12) periods = 12;         /* more would look like fewer */
    for (i = 0; i < 3; i++, middle = next)
        for (cents = -kCents[i][0]; cents <= kCents[i][0]; cents += kCents[i][1]) {
            const double lag = periods * period * pow(2, (middle + cents) / 1200.0);
            const double v = Alike(x, n, lag);

            if (v > best) { best = v; at = lag; next = middle + cents; }
        }
    if (Alike(x, n, period / 2) > 0.98) return 0;       /* an octave higher */
    return best > 0.6 ? periods * rate / at : 0;
}

/* ---- files ---- */

static void Put(FILE *f, unsigned long v, int bytes)
{
    for (; bytes > 0; bytes--, v >>= 8) fputc((int)(v & 255), f);
}

double Band_Hz(int band)
{
    return 100 * pow(2, band / 3.0);
}

void Measure_Bands(double *band, const float *x, int n, double rate)
{
    const int window = (int)(rate / 5);
    int b, i;

    for (b = 0; b < BANDS; b++) {
        /* a band-pass a third of an octave wide, twice */
        const double w = TWO_PI * Band_Hz(b) / rate, alpha = sin(w) / (2 * 4.32), a0 = 1 + alpha;
        const double b0 = alpha / a0, a1 = -2 * cos(w) / a0, a2 = (1 - alpha) / a0;
        double in1 = 0, in2 = 0, m1 = 0, m2 = 0, y1 = 0, y2 = 0, sum = 0, most = 0;

        band[b] = -120;
        if (Band_Hz(b) > 0.45 * rate) continue;
        for (i = 0; i < n; i++) {
            const double m = b0 * (x[i] - in2) - a1 * m1 - a2 * m2;
            const double y = b0 * (m - m2) - a1 * y1 - a2 * y2;

            in2 = in1;
            in1 = x[i];
            m2 = m1;
            m1 = m;
            y2 = y1;
            y1 = y;
            sum += y * y;
            if ((i + 1) % window && i + 1 < n) continue;
            if (sum > most) most = sum;
            sum = 0;
        }
        band[b] = 10 * log10(most / window + 1e-12);
    }
}

void Wav_Write(const char *path, const float *x, int n, double rate, int bits)
{
    const int bytes = bits / 8;
    const unsigned long hz = (unsigned long)(rate + 0.5);
    FILE *f = fopen(path, "wb");
    int i;

    if (!f) Fail("cannot write %s", path);
    fputs("RIFF", f);
    Put(f, (unsigned long)(36 + n * bytes + (n * bytes & 1)), 4);
    fputs("WAVEfmt ", f);
    Put(f, 16, 4);
    Put(f, 1, 2);
    Put(f, 1, 2);
    Put(f, hz, 4);
    Put(f, hz * (unsigned long)bytes, 4);
    Put(f, (unsigned long)bytes, 2);
    Put(f, (unsigned long)bits, 2);
    fputs("data", f);
    Put(f, (unsigned long)(n * bytes), 4);
    for (i = 0; i < n; i++) {
        if (bits == 8) Put(f, (unsigned long)((int)floor(x[i] * 128 + 0.5) + 128), 1);
        else Put(f, (unsigned long)(int)floor(x[i] * 32767 + 0.5) & 0xFFFF, 2);
    }
    if (n * bytes & 1) fputc(0, f);
    fclose(f);
}

static unsigned long Get(const unsigned char *p, int bytes)
{
    unsigned long v = 0;

    while (bytes-- > 0) v = v << 8 | p[bytes];
    return v;
}

/* Only one channel of 8 or 16 bits. The number of samples, or 0. */
int Wav_Read(const char *path, float **x, double *rate)
{
    FILE *f = fopen(path, "rb");
    unsigned char *all;
    long size, at = 12;
    int bits = 0, n = 0, i;

    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    rewind(f);
    all = malloc((size_t)size + 8);
    if (fread(all, 1, (size_t)size, f) != (size_t)size) size = 0;
    fclose(f);
    while (at + 8 <= size) {
        const long len = (long)Get(all + at + 4, 4);

        if (!memcmp(all + at, "fmt ", 4)) {
            if (Get(all + at + 10, 2) != 1) break;
            *rate = (double)Get(all + at + 12, 4);
            bits = (int)Get(all + at + 22, 2);
        } else if (!memcmp(all + at, "data", 4) && (bits == 8 || bits == 16)
                   && at + 8 + len <= size) {
            n = (int)(len / (bits / 8));
            *x = calloc((size_t)n + 1, sizeof(float));
            for (i = 0; i < n; i++)
                (*x)[i] = bits == 8 ? (float)((all[at + 8 + i] - 128) / 128.0)
                    : (float)((short)Get(all + at + 8 + 2 * i, 2) / 32768.0);
            break;
        }
        at += 8 + len + (len & 1);
    }
    free(all);
    return n;
}
