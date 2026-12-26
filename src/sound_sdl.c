/*
 * sound_sdl.c -- SDL audio mixer behind sound.h.
 *
 * Eight effect voices and one looping music stream, mixed in the callback of
 * SDL_OpenAudioDevice (SDL 2.0.3). Sounds are WAV files loaded at start and
 * converted to 22050 Hz mono. Every start, stop and steal is ramped so it
 * does not click, and the sum passes a soft limiter so it never wraps. With
 * no audio device or no files every call does nothing.
 */
#include "sound.h"
#include "sdl_backend.h"
#include <clog.h>

#define RATE          22050
#define VOICES        8
#define UNITY         256
#define SFX_GAIN      220           /* of UNITY */
#define MUSIC_GAIN    140
#define RAMP_IN       32            /* samples */
#define RAMP_OUT      128
#define KNEE          22000         /* limiting starts here */
#define REPEAT_GUARD  (RATE / 33)   /* same effect again within 30 ms */

typedef struct {
    Sint16 *data;
    int     len;
} Clip;

typedef struct {
    const Clip *clip;
    int         pos;
    short       id;
    short       priority;
    int         last;               /* last sample output, for stealing */
} Voice;

static SDL_AudioDeviceID gDevice;
static Clip  gClip[SND_FILES];       /* every take */
static short gFirst[SND_COUNT];      /* a sound's first in gClip */
static Clip  gMusicClip[MUS_MATCH + 1];     /* indexed by MUS_* */
static Voice gVoice[VOICES];
static int   gEnabled = 1;
static int   gAway;                  /* in the background: quiet, choice kept */
static short gVolume = SND_VOLUME_DEFAULT;

/* Owned by the callback; changed only with the device locked. */
static int gMaster = UNITY * SND_VOLUME_DEFAULT / SND_VOLUME_MAX;
static int gMusicTrack = MUS_NONE, gMusicWanted = MUS_NONE;
static int gMusicPos, gMusicFade;
static int gTail;                   /* decays to zero after a cut voice */

static Sint16 Limit(int x)
{
    int room = 32767 - KNEE;
    int over;

    if (x > KNEE) {
        over = x - KNEE;
        return (Sint16)(KNEE + (int)((Sint64)room * over / (over + room)));
    }
    if (x < -KNEE) {
        over = -KNEE - x;
        return (Sint16)(-KNEE - (int)((Sint64)room * over / (over + room)));
    }
    return (Sint16)x;
}

/* The next sample of every voice, ramped at both ends. */
static int EffectsSample(void)
{
    int sum = 0, v;

    for (v = 0; v < VOICES; v++) {
        Voice *vc = &gVoice[v];
        int s, left;
        if (vc->clip == NULL) continue;
        s = vc->clip->data[vc->pos] * SFX_GAIN / UNITY;
        left = vc->clip->len - vc->pos;
        if (vc->pos < RAMP_IN) s = s * vc->pos / RAMP_IN;
        if (left <= RAMP_OUT) s = s * (left - 1) / RAMP_OUT;
        vc->last = s;
        sum += s;
        if (++vc->pos >= vc->clip->len) vc->clip = NULL;
    }
    return sum;
}

/* The next sample of the music: it fades out, changes and fades in. */
static int MusicSample(void)
{
    const Clip *m = &gMusicClip[gMusicTrack];
    int s;

    if (gMusicTrack != gMusicWanted) {
        if (gMusicFade > 0 && m->data != NULL) {
            gMusicFade--;
        } else {
            gMusicTrack = gMusicWanted;
            gMusicPos = 0;
            gMusicFade = 0;
            m = &gMusicClip[gMusicTrack];
        }
    } else if (gMusicFade < RATE / 8) {
        gMusicFade++;
    }
    /* MUS_NONE has no data; a tune played once stays at its end */
    if (m->data == NULL || gMusicPos >= m->len) return 0;
    s = m->data[gMusicPos] * MUSIC_GAIN / UNITY * gMusicFade / (RATE / 8);
    if (++gMusicPos >= m->len && gMusicTrack != MUS_MATCH) gMusicPos = 0;
    return s;
}

static void SDLCALL Mix(void *userdata, Uint8 *stream, int bytes)
{
    Sint16 *out = (Sint16 *)stream;
    int n = bytes / 2;
    int i;
    int target = gEnabled && !gAway ? UNITY * gVolume / SND_VOLUME_MAX : 0;

    (void)userdata;
    for (i = 0; i < n; i++) {
        int sum = EffectsSample() + MusicSample() + gTail;

        gTail -= gTail / 32 + (gTail > 0) - (gTail < 0);

        if (gMaster < target) gMaster++;
        else if (gMaster > target) gMaster--;
        out[i] = Limit((int)((Sint64)sum * gMaster / UNITY));
    }
}

/* Load resources/sfx/sdl/<name>.wav as 22050 Hz mono in native byte order. */
#define WAV_MOST 0x1000000U     /* bytes: 16 MB, minutes of music */

static void LoadClip(const char *name, Clip *clip)
{
    char rel[64], path[1200];
    SDL_AudioSpec spec;
    SDL_AudioCVT cvt;
    Uint8 *wav = NULL, *buf;
    Uint32 len = 0;

    clip->data = NULL;
    clip->len = 0;
    SDL_snprintf(rel, sizeof(rel), "sfx/sdl/%s.wav", name);
    if (Assets_Find(rel, path, sizeof(path)) != 0 ||
        SDL_LoadWAV(path, &spec, &wav, &len) == NULL) {
        CLOG_WARN("Sound %s not loaded", rel);
        return;
    }
    if (len > WAV_MOST) {       /* what it grows to is counted in an int */
        CLOG_WARN("Sound %s is too long", rel);
        SDL_FreeWAV(wav);
        return;
    }
    if (SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq,
                          AUDIO_S16SYS, 1, RATE) < 0) {
        CLOG_WARN("Sound %s: cannot convert", rel);
        SDL_FreeWAV(wav);
        return;
    }
    buf = (Uint8 *)SDL_malloc((size_t)len *
                              (size_t)(cvt.needed ? cvt.len_mult : 1) + 2);
    if (buf != NULL) {
        SDL_memcpy(buf, wav, len);
        cvt.buf = buf;
        cvt.len = (int)len;
        cvt.len_cvt = (int)len;
        if (!cvt.needed || SDL_ConvertAudio(&cvt) == 0) {
            clip->data = (Sint16 *)buf;
            clip->len = cvt.len_cvt / 2;
        }
        if (clip->len == 0) {
            SDL_free(buf);
            clip->data = NULL;
        }
    }
    SDL_FreeWAV(wav);
}

static void LoadTakes(void)
{
    char name[32];
    int id, take, at = 0;

    for (id = 0; id < SND_COUNT; id++) {
        gFirst[id] = (short)at;
        for (take = 1; take <= kSounds[id].takes; take++) {
            SDL_snprintf(name, sizeof(name), "%s-%d", kSounds[id].name, take);
            LoadClip(name, &gClip[at++]);
        }
    }
}

void Sound_Init(void)
{
    SDL_AudioSpec want;

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        CLOG_WARN("No audio: %s", SDL_GetError());
        return;
    }
    LoadTakes();
    LoadClip("mus_title", &gMusicClip[MUS_TITLE]);
    LoadClip("mus_game", &gMusicClip[MUS_GAME]);
    LoadClip("mus_sudden", &gMusicClip[MUS_SUDDEN]);
    LoadClip("mus_match", &gMusicClip[MUS_MATCH]);

    SDL_zero(want);
    want.freq = RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    want.callback = Mix;
    gDevice = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (gDevice == 0) {
        CLOG_WARN("No audio device: %s", SDL_GetError());
        return;
    }
    SDL_PauseAudioDevice(gDevice, 0);
}

void Sound_Shutdown(void)
{
    int i;

    if (gDevice != 0) {
        SDL_CloseAudioDevice(gDevice);
        gDevice = 0;
    }
    for (i = 0; i < SND_FILES; i++) {
        SDL_free(gClip[i].data);
        gClip[i].data = NULL;
    }
    for (i = 0; i <= MUS_MATCH; i++) {
        SDL_free(gMusicClip[i].data);
        gMusicClip[i].data = NULL;
    }
    SDL_zero(gVoice);
    gMusicTrack = gMusicWanted = MUS_NONE;
    gTail = 0;
}

void Sound_Idle(void) { /* the audio thread does the work */ }

/* Whether this sound is only just starting: another is not put on top. */
static int JustStarted(short id)
{
    short v;

    for (v = 0; v < VOICES; v++)
        if (gVoice[v].clip != NULL && gVoice[v].id == id &&
            gVoice[v].pos < REPEAT_GUARD) return 1;
    return 0;
}

/* A free voice, else the least important and of those the furthest along. */
static Voice *PickVoice(void)
{
    Voice *pick = &gVoice[0];
    short v;

    for (v = 0; v < VOICES; v++) {
        Voice *vc = &gVoice[v];
        if (vc->clip == NULL) return vc;
        if (vc->priority < pick->priority ||
            (vc->priority == pick->priority && vc->pos > pick->pos)) pick = vc;
    }
    return pick;
}

/* The device is locked: the callback uses the voices too. */
static void Start(short id, const Clip *take)
{
    short rank = kSounds[id].rank;
    Voice *pick;

    if (JustStarted(id)) return;
    pick = PickVoice();
    if (pick->clip != NULL) {
        if (rank < pick->priority) return;
        gTail += pick->last;
    }
    pick->clip = take;
    pick->pos = 0;
    pick->last = 0;
    pick->id = id;
    pick->priority = rank;
}

void Sound_Post(short id)
{
    const Clip *take;

    if (gDevice == 0 || !gEnabled || gAway || id < 0 || id >= SND_COUNT)
        return;
    take = &gClip[gFirst[id] + Sound_NextTake(id, kSounds[id].takes)];
    if (take->data == NULL) return;
    SDL_LockAudioDevice(gDevice);
    Start(id, take);
    SDL_UnlockAudioDevice(gDevice);
}

void Sound_Music(short track)
{
    if (track < MUS_NONE || track > MUS_MATCH) track = MUS_NONE;
    if (gDevice == 0) return;
    SDL_LockAudioDevice(gDevice);
    gMusicWanted = track;
    SDL_UnlockAudioDevice(gDevice);
}

void Sound_SetEnabled(int on)
{
    if (gDevice != 0) SDL_LockAudioDevice(gDevice);
    gEnabled = on != 0;
    if (gDevice != 0) SDL_UnlockAudioDevice(gDevice);
}

int Sound_IsEnabled(void) { return gEnabled; }

void Sound_Suspend(int away)
{
    if (gDevice != 0) SDL_LockAudioDevice(gDevice);
    gAway = away != 0;
    if (gDevice != 0) SDL_UnlockAudioDevice(gDevice);
}

void Sound_SetVolume(short level)
{
    if (level < 0) level = 0;
    if (level > SND_VOLUME_MAX) level = SND_VOLUME_MAX;
    if (gDevice != 0) SDL_LockAudioDevice(gDevice);
    gVolume = level;
    if (gDevice != 0) SDL_UnlockAudioDevice(gDevice);
}

short Sound_Volume(void) { return gVolume; }
