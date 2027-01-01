/* measure.h -- What can be known of a sound without ears. */
#ifndef MEASURE_H
#define MEASURE_H

typedef struct {
    double peak;                /* 1 is all there is */
    double loud, most;          /* dB(A) under a full square wave: mean, and
                                 * the loudest 0.4 s */
    double part;                /* of its energy between 300 Hz and 6 kHz */
    double low, high;           /* of its energy below, above */
    double seam, step;          /* the step from its end to its start, and the
                                 * largest of all others */
} Measure;

void Measure_Sound(Measure *m, const float *x, int n, double rate);
#define BANDS 20                /* thirds of an octave, from 100 Hz to 8 kHz */
/* The most each band has in any fifth of a second, dB. */
void Measure_Bands(double *band, const float *x, int n, double rate);
double Band_Hz(int band);
/* The pitch in Hz near `hz` of n samples; 0 if there is none. */
double Measure_Pitch(const float *x, int n, double rate, double hz);
void Wav_Write(const char *path, const float *x, int n, double rate, int bits);
int Wav_Read(const char *path, float **x, double *rate);

#endif
