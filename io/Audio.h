/*
 * @cond
 * The following section will be excluded from the documentation.
 */
/* *********************************************************************************************************************
PicoMite MMBasic

audio.h

<COPYRIGHT HOLDERS>  Geoff Graham, Peter Mather
Copyright (c) 2021, <COPYRIGHT HOLDERS> All rights reserved.
Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:
1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer
   in the documentation and/or other materials provided with the distribution.
3. The name MMBasic be used when referring to the interpreter in any documentation and promotional material and the original copyright message be displayed
   on the console at startup (additional copyright messages may be added).
4. All advertising materials mentioning features or use of this software must display the following acknowledgement: This product includes software developed
   by the <copyright holder>.
5. Neither the name of the <copyright holder> nor the names of its contributors may be used to endorse or promote products derived from this software
   without specific prior written permission.
THIS SOFTWARE IS PROVIDED BY <COPYRIGHT HOLDERS> AS IS AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL <COPYRIGHT HOLDERS> BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

************************************************************************************************************************/

#ifndef AUDIO_HEADER
#define AUDIO_HEADER

/* ============================================================================
 * Function declarations
 * ============================================================================ */
#if !defined(INCLUDE_COMMAND_TABLE) && !defined(INCLUDE_TOKEN_TABLE)

void CloseAudio(int all);
void StopAudio(void);
/* Native signed-16 PCM; one frame is one mono or stereo sample pair.
   The callback is called outside the audio IRQ and returns frames written;
   zero means end of stream. The destination is writable only during the call. */
#ifndef PM_PCM_CALLBACK_DEFINED
#define PM_PCM_CALLBACK_DEFINED
typedef unsigned (*pm_pcm_callback)(int16_t *dst, unsigned capacity_frames, void *userdata);
#endif
void PCMPlay(const int16_t *samples, unsigned frames, unsigned rate, unsigned channels);
void PCMStart(unsigned rate, unsigned channels, pm_pcm_callback callback, void *userdata);
void PCMStartOwned(unsigned rate, unsigned channels, pm_pcm_callback callback, void *userdata, int tcc_owned);
void PCMStop(void);
int PCMPlaying(void);
void PCMPoll(void);
void PCMRunCleanup(void);
void wavcallback(char *p);
#ifdef USBKEYBOARD
void PlayMemWav(const unsigned char *data, unsigned int len);
#endif /* USBKEYBOARD */
void mp3callback(char *p, int position);
void flaccallback(char *p);
void midicallback(char *p);
void modcallback(char *p);
void audioInterrupt(void);
void CheckAudio(void); /* keeps playback fed from a long C loop (image decoders) */
void checkWAVinput(void);
#ifdef LOADER
/* A loadable program's sound (Loader.c's audio_start, audio_stop, audio_lock and audio_unlock): Audio.c */
int AppSoundStart(void (*fill)(int16_t *buf, uint32_t frames));
void AppSoundStop(void);
void AppSoundHold(int hold);
extern int AppSoundIRQ; /* the spare interrupt that the wrap interrupt pends for a refill (SDCard.c) */
#endif

/* ============================================================================
 * Constants
 * ============================================================================ */
#define WAV_BUFFER_SIZE 8192

/* Audio output kinds. AUDIO_BLUETOOTH is OPTION AUDIO BLUETOOTH on the BT
   host builds: samples go to a Bluetooth speaker through bluetooth/BTAudio.c,
   which takes them with bt_audio_pull() instead of the PWM wrap interrupt. */
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
#define AUDIO_BLUETOOTH (Option.audio_bluetooth != 0)
/* OPTION AUDIO BLUETOOTH [idle]: seconds of silence before the stream is
   suspended, 0 for never (stored as idle + 1). */
#define AUDIO_BLUETOOTH_IDLE (Option.audio_bluetooth - 1)
void bt_audio_pull(int16_t *pcm, int frames, uint32_t out_rate);
bool bt_audio_playing(void);
extern volatile uint32_t bt_audio_underruns;
#else
#define AUDIO_BLUETOOTH 0
#endif
#ifdef NOPWMAUDIO
/* No PWM or SPI DAC output in this build (the BT host builds): only I2S and
   Bluetooth, both signed 16-bit. PWM/SPI settings left in Option by another
   firmware are ignored. */
#define AUDIO_PWM 0
#define AUDIO_CONFIGURED (Option.audio_i2s_bclk || AUDIO_BLUETOOTH)
#define AUDIO_SIGNED16 1
#else
/* PWM audio output (OPTION AUDIO pin, pin). */
#define AUDIO_PWM (Option.AUDIO_L != 0)
/* Some audio output is configured: PWM, SPI DAC, VS1053, I2S or Bluetooth. */
#define AUDIO_CONFIGURED (Option.AUDIO_L || Option.AUDIO_CLK_PIN || Option.audio_i2s_bclk || AUDIO_BLUETOOTH)
/* The swing buffers hold signed 16-bit samples (I2S, Bluetooth) rather than
   the 12-bit levels the PWM and SPI DAC outputs take. */
#define AUDIO_SIGNED16 (Option.audio_i2s_bclk || AUDIO_BLUETOOTH)
#endif
extern int AudioCurrentRate;

/* ============================================================================
 * Type definitions - Audio playback state enumeration
 * ============================================================================ */
typedef enum
{
   P_PAUSE_TONE,
   P_PAUSE_FLAC,
   P_PAUSE_MP3,
   P_PAUSE_SOUND,
   P_PAUSE_MOD,
   P_PAUSE_ARRAY,
   P_PAUSE_WAV,
   P_PAUSE_SAMPLE,
   P_PAUSE_BBC,
   P_STOP,
   P_NOTHING,
   P_TONE,
   P_SOUND,
   P_WAV,
   P_FLAC,
   P_MP3,
   P_MIDI,
   P_SYNC,
   P_MOD,
   P_STREAM,
   P_ARRAY,
   P_SAMPLE,
   P_WAVOPEN,
   P_BBC,
   P_PAUSE_PCM, /* appended: keep pre-existing state values unchanged */
   P_PCM,
   P_APP /* a loadable program's sound: its fill makes the stream (AppSoundStart) */
} e_CurrentlyPlaying;

/* ============================================================================
 * Type definitions - File list structure
 * ============================================================================ */
typedef struct sa_flist
{
   char fn[FF_MAX_LFN];
} a_flist;

/* ============================================================================
 * External variables - Playback state
 * ============================================================================ */
extern const char *const PlayingStr[];
extern volatile e_CurrentlyPlaying CurrentlyPlaying;

/* ============================================================================
 * External variables - WAV playback
 * ============================================================================ */
extern char *WAVInterrupt;
extern bool WAVcomplete;
extern int WAV_fnbr;
extern volatile int wav_filesize;
extern volatile int ppos; // Playing position for PLAY WAV
extern char WAVfilename[FF_MAX_LFN];
extern volatile int swingbuf, nextbuf, playreadcomplete;

/* ============================================================================
 * External variables - Audio configuration
 * ============================================================================ */
extern int PWM_FREQ;
extern volatile uint8_t mono;
extern volatile uint8_t audiorepeat;
extern uint8_t trackplaying, trackstoplay;

/* ============================================================================
 * External variables - Volume control
 * ============================================================================ */
extern volatile int vol_left, vol_right;
extern volatile int vol_target_left, vol_target_right;

/* ============================================================================
 * External variables - Buffers
 * ============================================================================ */
extern char *sbuff1, *sbuff2, *modbuff;
extern int16_t *g_buff1, *g_buff2;
extern uint16_t *playbuff;
extern int16_t *uplaybuff;
extern volatile uint32_t bcount[3];

/* ============================================================================
 * External variables - Audio output
 * ============================================================================ */
extern uint16_t left, right;
extern void (*AudioOutput)(uint16_t left, uint16_t right);
/* A sound stopped while it is heard fades out over AUDIO_FADE_US first (#169): AudioFade is how many 64ths its level
   is down, 0 for no fade (AudioStopInterrupt, Audio.c; on_pwm_wrap, SDCard.c) */
#define AUDIO_FADE_US 5000
extern volatile int AudioFade;

/* ============================================================================
 * External variables - Sound synthesis (per-sound channel)
 * ============================================================================ */
extern volatile int sound_v_left[MAXSOUNDS];
extern volatile int sound_v_right[MAXSOUNDS];
extern volatile int sound_v_target_left[MAXSOUNDS];
extern volatile int sound_v_target_right[MAXSOUNDS];
extern volatile float sound_PhaseAC_left[MAXSOUNDS];
extern volatile float sound_PhaseAC_right[MAXSOUNDS];
extern volatile float sound_PhaseM_left[MAXSOUNDS];
extern volatile float sound_PhaseM_right[MAXSOUNDS];
extern volatile unsigned short *sound_mode_left[MAXSOUNDS];
extern volatile unsigned short *sound_mode_right[MAXSOUNDS];

/* ============================================================================
 * External variables - Phase accumulators
 * ============================================================================ */
extern volatile float PhaseM_left, PhaseM_right;
extern volatile float PhaseAC_left, PhaseAC_right;
extern volatile unsigned char PWM_count;
extern volatile uint64_t SoundPlay;

/* ============================================================================
 * External variables - Waveform tables
 * ============================================================================ */
extern const unsigned short SineTable[4096];
extern const unsigned short nulltable[];
extern const unsigned short squaretable[];

/* ============================================================================
 * External variables - Hardware SPI configuration
 * ============================================================================ */
extern uint16_t AUDIO_SPI;
extern uint16_t AUDIO_CLK_PIN, AUDIO_MOSI_PIN, AUDIO_MISO_PIN;
extern uint16_t AUDIO_CS_PIN, AUDIO_RESET_PIN, AUDIO_DREQ_PIN;
extern uint16_t AUDIO_DCS_PIN, AUDIO_LDAC_PIN;

/* ============================================================================
 * External variables - Audio streaming
 * ============================================================================ */
extern int streamsize;
extern volatile int *streamwritepointer;
extern volatile int *streamreadpointer;
extern char *streambuffer;

/* ============================================================================
 * External variables - Playlist
 * ============================================================================ */
extern a_flist *alist;
#define MAXALBUM 20 /* tracks in an album: a directory played, or the file manager's marked files */
extern int PlayAlbumTrack(int n);

/* ============================================================================
 * BBC Micro sound engine (AudioBBC.c) - PLAY BBC SOUND / PLAY BBC ENVELOPE
 * ============================================================================ */
#define BBC_BUFFER_SIZE (AUDIO_BLUETOOTH ? 4096 : 2048) // 2048: ~11.6ms at 44100Hz stereo (512 frames * 2ch * 2 bytes); see TONE_BUFFER_SIZE
extern int fillBBCBuffer(char *buf, int bufsize);
extern int BBCSoundQueue(int chan, int amp, int pitch, int dur);
extern int BBCSoundFree(int chan); /* free note-queue slots; chan -1 = the fewest of the four */
extern void BBCEnvelope(const uint8_t *e);
extern void BBCSoundReset(void);
extern void BBCSoundRelease(void);

#endif /* !defined(INCLUDE_COMMAND_TABLE) && !defined(INCLUDE_TOKEN_TABLE) */

#endif /* AUDIO_HEADER */

/*  @endcond */