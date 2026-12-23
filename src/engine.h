#ifndef ENGINE_H
#define ENGINE_H
#include <stdint.h>
#include <stddef.h>

#define DEFAULT_BITRATE 448000
#define MIN_BITRATE     64000
#define MAX_BITRATE     510000
#define DEFAULT_COMPLEXITY 10
#define FRAME_MS_FIXED  20

/* Opus ctl request/enum values (libopus 1.6.1) */
#define OPUSCTL_AUTO       (-1000)  /* auto */
#define OPUSCTL_BW_NARROWBAND 1101
#define OPUSCTL_BW_MEDIUMBAND 1102
#define OPUSCTL_BW_WIDEBAND  1103
#define OPUSCTL_BW_SUPERWIDEBAND 1104
#define OPUSCTL_BW_FULLBAND   1105
#define OPUSCTL_SIG_VOICE 3001
#define OPUSCTL_SIG_MUSIC 3002
#define OPUSCTL_APP_VOIP     2048
#define OPUSCTL_APP_AUDIO    2049
#define OPUSCTL_APP_LOWDELAY 2051

/* bandwidth index: 0=auto, 1=NARROW, 2=MED, 3=WIDE, 4=SWB, 5=FB */
enum { BW_AUTO_IDX = 0, BW_NARROW_IDX = 1, BW_MED_IDX = 2, BW_WIDE_IDX = 3, BW_SWB_IDX = 4, BW_FB_IDX = 5 };
/* signal index: 0=auto, 1=voice, 2=music */
enum { SIG_AUTO_IDX = 0, SIG_VOICE_IDX = 1, SIG_MUSIC_IDX = 2 };
/* application index: 0=voip, 1=audio, 2=lowdelay */
enum { APP_VOIP_IDX = 0, APP_AUDIO_IDX = 1, APP_LOWDELAY_IDX = 2 };

#define LSB_DEPTH_MIN 8
#define LSB_DEPTH_MAX 24

enum { ENGINE_OK = 0, ENGINE_BAD_PE, ENGINE_SIG, ENGINE_LAYOUT, ENGINE_NO_CAVE, ENGINE_ALREADY };

typedef struct {
    int  code;
    char detail[96];
    int  sites;
    int  skipped;
} engine_result;

typedef struct {
    int bitrate;      /* bits per second, 64000..510000 */
    int raw;          /* legacy: 1 when every voice processing stage is off */
    int channels;     /* 1 = mono, 2 = stereo */
    int complexity;   /* 0..10 */
    int dtx;          /* 1 = leave DTX/VAD alone, 0 = force it off */
    int frame_ms;     /* reserved, always 20: Discord's Opus pipeline is fixed at 20 ms */
    int aec;          /* 1 = keep echo cancellation, 0 = disable it */
    int krisp;        /* 1 = keep noise suppression, 0 = disable it */
    int agc;          /* 1 = keep automatic gain control, 0 = disable it */
    int duck;         /* 1 = keep windows ducking, 0 = disable it */
    /* new Opus encoder options */
    int vbr;                 /* 0 = CBR (hard), 1 = VBR */
    int vbr_constraint;      /* 0 = unconstrained VBR, 1 = constrained VBR (default) */
    int fec;                 /* 0 = inband FEC off, 1 = inband FEC on */
    int packet_loss;         /* 0..100 percent */
    int bandwidth;           /* BW_*_IDX */
    int max_bandwidth;       /* BW_*_IDX */
    int signal;              /* SIG_*_IDX */
    int lsb_depth;           /* 8..24 */
    int prediction_disabled; /* 0 = prediction on, 1 = prediction off */
    int application;         /* APP_*_IDX */
} engine_options;

void engine_set_raw(engine_options *o, int raw);
int  engine_is_raw(const engine_options *o);

int engine_opt_bw_code(int idx);   /* BW_*_IDX -> libopus code */
int engine_opt_sig_code(int idx); /* SIG_*_IDX -> libopus code */
int engine_opt_app_code(int idx); /* APP_*_IDX -> libopus code */

int engine_marker(const uint8_t *d, size_t n, engine_options *out);

engine_result engine_patch(uint8_t *d, size_t n, engine_options opt);

#endif
