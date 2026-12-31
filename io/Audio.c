/***********************************************************************************************************************
PicoMite MMBasic

audio.c

<COPYRIGHT HOLDERS>  Geoff Graham, Peter Mather
Copyright (c) 2021, <COPYRIGHT HOLDERS> All rights reserved.
Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:
1.	Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2.	Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer
	in the documentation and/or other materials provided with the distribution.
3.	The name MMBasic be used when referring to the interpreter in any documentation and promotional material and the original copyright message be displayed
	on the console at startup (additional copyright messages may be added).
4.	All advertising materials mentioning features or use of this software must display the following acknowledgement: This product includes software developed
	by the <copyright holder>.
5.	Neither the name of the <copyright holder> nor the names of its contributors may be used to endorse or promote products derived from this software
	without specific prior written permission.
THIS SOFTWARE IS PROVIDED BY <COPYRIGHT HOLDERS> AS IS AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL <COPYRIGHT HOLDERS> BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

************************************************************************************************************************/
/**
 * @file Audio.c
 * @author Geoff Graham, Peter Mather
 * @brief Source for Audio MMBasic command
 */
/**
 * @cond
 * The following section will be excluded from the documentation.
 */
#include <stdio.h>
#include <stdbool.h> // Pascal
#include <stdint.h>	 // Pascal
#include "ffconf.h"
#include "hardware/pwm.h"
#include "hardware/irq.h"
#include "hardware/flash.h"
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#define DRWAV_COPY_MEMORY(dst, src, sz) memcpy((dst), (src), (sz))
#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_SIMD
#define DR_WAV_NO_STDIO
#include "dr_wav.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_CRC
#define DR_FLAC_NO_SIMD
#define DR_FLAC_NO_OGG
#define FLAC_BUFFER_SIZE WAV_BUFFER_SIZE
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
// #define DRMP3_COPY_MEMORY(dst, src, sz) memcpy((dst), (src), (sz))
// #define DRMP3_ZERO_MEMORY(p, sz) memset((p), 0, (sz))
// #define DR_MP3_FLOAT_OUTPUT
#define DR_MP3_ONLY_MP3
#define DR_MP3_NO_SIMD
#define DRMP3_DATA_CHUNK_SIZE 32768
#define MP3_BUFFER_SIZE WAV_BUFFER_SIZE
#ifdef rp2350
#include "dr_mp3.h"
#define MOD_BUFFER_SIZE WAV_BUFFER_SIZE
/* The frames in each refill of a MOD file's two buffers: 512, as on the RP2040 (and the CMM2), so PLAY MODSAMPLE is
   heard one to two buffers after the command, 12 to 23 ms at 44100, not 46 to 93 ms (they were 2048). A statement
   longer than a buffer that does not run the routine checks makes the music repeat a piece. Bluetooth keeps 2048:
   its bursts are up to 1024 frames (below). */
#define MOD_FRAMES (AUDIO_BLUETOOTH ? MOD_BUFFER_SIZE / 4 : 512)
#else
#define MOD_BUFFER_SIZE (WAV_BUFFER_SIZE / 4)
#define MOD_FRAMES (MOD_BUFFER_SIZE / 4)
#endif
/* Bluetooth output takes samples in bursts of up to 1024 frames (BTAudio.c's
   encoder tick) where the PWM interrupt takes one at a time, so each swing
   buffer has to hold a whole burst; the extra latency is nothing beside the
   speaker's own. */
#define TONE_BUFFER_SIZE (AUDIO_BLUETOOTH ? 4096 : 704)  // 704: ~4ms at 44100Hz stereo (176 frames * 2ch * 2 bytes)
#define SOUND_BUFFER_SIZE (AUDIO_BLUETOOTH ? 4096 : 704) // 704: ~4ms at 44100Hz stereo (176 frames * 2ch * 2 bytes)
#include "hardware/pio.h"
#include "hardware/pio_instructions.h"
#include "dr_flac.h"
#include "hxcmod.h"
#include "VS1053.h"
#if defined(NOVS1053)
#define AUDIO_USES_VS1053 0
#else
#define AUDIO_USES_VS1053 (Option.AUDIO_MISO_PIN != 0)
#endif
extern BYTE MDD_SDSPI_CardDetectState(void);
extern int InitSDCard(void);
extern const int ErrorMap[21];
extern char *GetCWD(void);
extern void ErrorCheck(int fnbr);
extern const int mapping[101];
extern int getsound(int i, int mode);
extern PIO pioi2s;
extern uint8_t i2ssm;
#if defined(PICOMITE) || defined(PICOMITEMIN)
#include "pico/mutex.h"
extern mutex_t frameBufferMutex;
#endif
static int arraypos = 0;
static int arraysize = 0;
short *leftarray = NULL, *rightarray = NULL;

#ifdef rp2350
// ADSR envelope state for PLAY SAMPLE (per-channel: 0=left, 1=right)
typedef enum
{
	ADSR_IDLE,
	ADSR_ATTACK,
	ADSR_DECAY,
	ADSR_SUSTAIN,
	ADSR_RELEASE
} e_ADSRPhase;
static volatile e_ADSRPhase adsr_phase[2] = {ADSR_IDLE, ADSR_IDLE};
static volatile int32_t adsr_level[2] = {0, 0}; // current envelope level in 16.16 fixed-point (0 to 2000<<16)
static volatile int32_t adsr_attack_inc[2];		// increment per sample during attack phase
static volatile int32_t adsr_decay_dec[2];		// decrement per sample during decay phase
static volatile int32_t adsr_sustain_level[2];	// sustain level in 16.16 fixed-point
static volatile int32_t adsr_release_dec[2];	// decrement per sample during release phase
static volatile int sample_looping = 0;			// flag: 1 = looping waveform for PLAY SAMPLE
static uint32_t sample_phase[2] = {0, 0};		// 16.16 fixed-point position in waveform cycle
static uint32_t sample_phase_inc[2] = {0, 0};	// 16.16 fixed-point advance per output sample
static int sample_cycle_len = 0;				// number of int64 elements per waveform cycle
#endif

/********************************************************************************************************************************************
commands and functions
 each function is responsible for decoding a command
 all function names are in the form cmd_xxxx() (for a basic command) or fun_xxxx() (for a basic function) so, if you want to search for the
 function responsible for the NAME command look for cmd_name

 There are 4 items of information that are setup before the command is run.
 All these are globals.

 int cmdtoken	This is the token number of the command (some commands can handle multiple
				statement types and this helps them differentiate)

 char *cmdline	This is the command line terminated with a zero char and trimmed of leading
				spaces.  It may exist anywhere in memory (or even ROM).

 char *nextstmt	This is a pointer to the next statement to be executed.  The only thing a
				command can do with it is save it or change it to some other location.

 char *CurrentLinePtr  This is read only and is set to NULL if the command is in immediate mode.

 The only actions a command can do to change the program flow is to change nextstmt or
 execute longjmp(mark, 1) if it wants to abort the program.

 ********************************************************************************************************************************************/

// define the PWM output frequency for making a tone
const char *const PlayingStr[] = {"PAUSED TONE", "PAUSED FLAC", "PAUSED MP3", "PAUSED SOUND", "PAUSED MOD", "PAUSED ARRAY", "PAUSED WAV", "PAUSED SAMPLE", "PAUSED BBC", "PAUSED TTS", "OFF",
								  "OFF", "TONE", "SOUND", "WAV", "FLAC", "MP3",
								  "MIDI", "", "MOD", "STREAM", "ARRAY", "SAMPLE", "", "BBC", "PROGRAM", "TTS"};
volatile unsigned char PWM_count = 0;
volatile float PhaseM_left, PhaseM_right;
volatile uint64_t SoundPlay;

volatile e_CurrentlyPlaying CurrentlyPlaying = P_NOTHING;
volatile int v_left, v_right, vol_left = 100, vol_right = 100;
volatile int vol_target_left = 100, vol_target_right = 100;
char *wav_buf;			   // pointer to the buffer for received wav data
volatile int wav_filesize; // head and tail of the ring buffer for com1
volatile int tickspersample;
char *WAVInterrupt = NULL;
bool WAVcomplete;
int WAV_fnbr = 0;
int PWM_FREQ;
volatile int swingbuf = 0, nextbuf = 0, playreadcomplete = 1;
char *sbuff1 = NULL, *sbuff2 = NULL;
uint16_t *ubuff1, *ubuff2;
int16_t *g_buff1, *g_buff2;
char *modbuff = NULL;
modcontext *mcontext = NULL;
int modfilesamplerate = 22050;
char *pbuffp;
void audio_checks(void);
static int fillToneBuffer(char *buf, int bufsize);
static int fillSoundBuffer(char *buf, int bufsize);
uint16_t *playbuff;
int16_t *uplaybuff;
volatile int ppos = 0; // playing position for PLAY WAV
uint8_t nchannels;
volatile uint32_t bcount[3] = {0, 0, 0};
volatile int sound_v_left[MAXSOUNDS] = {[0 ... MAXSOUNDS - 1] = 25};
volatile int sound_v_right[MAXSOUNDS] = {[0 ... MAXSOUNDS - 1] = 25};
volatile int sound_v_target_left[MAXSOUNDS] = {[0 ... MAXSOUNDS - 1] = 25};
volatile int sound_v_target_right[MAXSOUNDS] = {[0 ... MAXSOUNDS - 1] = 25};
volatile float sound_PhaseAC_left[MAXSOUNDS], sound_PhaseAC_right[MAXSOUNDS];
volatile float sound_PhaseM_left[MAXSOUNDS], sound_PhaseM_right[MAXSOUNDS];
volatile unsigned short *sound_mode_left[MAXSOUNDS];
volatile unsigned short *sound_mode_right[MAXSOUNDS];
volatile uint8_t audiorepeat = 1;
volatile uint8_t mono;
// int debug = 0;
drwav *mywav;
drflac *myflac;
a_flist *alist = NULL;
uint8_t trackplaying = 0, trackstoplay = 0;
unsigned short *noisetable = NULL;
unsigned short *usertable = NULL;
const unsigned short whitenoise[2] = {0};
int noloop = 0;
int8_t XDCS = -1, XCS = -1, DREQ = -1, XRST = -1;
uint8_t midienabled = 0;
int streamsize = 0;
volatile int *streamwritepointer = NULL;
volatile int *streamreadpointer = NULL;
char *streambuffer = NULL;
char WAVfilename[FF_MAX_LFN] = {0};
#ifdef rp2350
drmp3 *mymp3;
#endif
void setrate(int rate);
void *my_malloc(size_t sz, void *pUserData)
{
	return GetMemory(sz);
}
void *my_realloc(void *p, size_t sz, void *pUserData)
{
	return ReAllocMemory((p), (sz));
}
void my_free(void *p, void *pUserData)
{
	FreeMemory((void *)p);
	p = NULL;
}
//*************************************************************************************

volatile float PhaseAC_left, PhaseAC_right;
// #define PSpeedDiv (PeripheralBusSpeed)/2
const unsigned short nulltable[1] = {97};
const unsigned short squaretable[1] = {99};
const unsigned short triangletable[1] = {96}; // (worked out in getsound, SDCard.c)
const unsigned short sawtable[1] = {98};
const unsigned short SineTable[4096] = {
	2000, 2003, 2006, 2009, 2012, 2015, 2017, 2020, 2023, 2026, 2029, 2032, 2035, 2038, 2041, 2044, 2047, 2050, 2052, 2055, 2058, 2061, 2064, 2067, 2070, 2073, 2076, 2079, 2082, 2084, 2087, 2090,
	2093, 2096, 2099, 2102, 2105, 2108, 2111, 2114, 2117, 2119, 2122, 2125, 2128, 2131, 2134, 2137, 2140, 2143, 2146, 2148, 2151, 2154, 2157, 2160, 2163, 2166, 2169, 2172, 2175, 2178, 2180, 2183,
	2186, 2189, 2192, 2195, 2198, 2201, 2204, 2207, 2209, 2212, 2215, 2218, 2221, 2224, 2227, 2230, 2233, 2235, 2238, 2241, 2244, 2247, 2250, 2253, 2256, 2259, 2261, 2264, 2267, 2270, 2273, 2276,
	2279, 2282, 2285, 2287, 2290, 2293, 2296, 2299, 2302, 2305, 2308, 2310, 2313, 2316, 2319, 2322, 2325, 2328, 2331, 2333, 2336, 2339, 2342, 2345, 2348, 2351, 2354, 2356, 2359, 2362, 2365, 2368,
	2371, 2374, 2376, 2379, 2382, 2385, 2388, 2391, 2394, 2396, 2399, 2402, 2405, 2408, 2411, 2413, 2416, 2419, 2422, 2425, 2428, 2430, 2433, 2436, 2439, 2442, 2445, 2448, 2450, 2453, 2456, 2459,
	2462, 2464, 2467, 2470, 2473, 2476, 2479, 2481, 2484, 2487, 2490, 2493, 2496, 2498, 2501, 2504, 2507, 2510, 2512, 2515, 2518, 2521, 2524, 2526, 2529, 2532, 2535, 2538, 2540, 2543, 2546, 2549,
	2552, 2554, 2557, 2560, 2563, 2565, 2568, 2571, 2574, 2577, 2579, 2582, 2585, 2588, 2590, 2593, 2596, 2599, 2602, 2604, 2607, 2610, 2613, 2615, 2618, 2621, 2624, 2626, 2629, 2632, 2635, 2637,
	2640, 2643, 2646, 2648, 2651, 2654, 2657, 2659, 2662, 2665, 2667, 2670, 2673, 2676, 2678, 2681, 2684, 2687, 2689, 2692, 2695, 2697, 2700, 2703, 2706, 2708, 2711, 2714, 2716, 2719, 2722, 2724,
	2727, 2730, 2732, 2735, 2738, 2741, 2743, 2746, 2749, 2751, 2754, 2757, 2759, 2762, 2765, 2767, 2770, 2773, 2775, 2778, 2781, 2783, 2786, 2789, 2791, 2794, 2797, 2799, 2802, 2804, 2807, 2810,
	2812, 2815, 2818, 2820, 2823, 2826, 2828, 2831, 2833, 2836, 2839, 2841, 2844, 2846, 2849, 2852, 2854, 2857, 2859, 2862, 2865, 2867, 2870, 2872, 2875, 2878, 2880, 2883, 2885, 2888, 2891, 2893,
	2896, 2898, 2901, 2903, 2906, 2908, 2911, 2914, 2916, 2919, 2921, 2924, 2926, 2929, 2931, 2934, 2937, 2939, 2942, 2944, 2947, 2949, 2952, 2954, 2957, 2959, 2962, 2964, 2967, 2969, 2972, 2974,
	2977, 2979, 2982, 2984, 2987, 2989, 2992, 2994, 2997, 2999, 3002, 3004, 3007, 3009, 3012, 3014, 3016, 3019, 3021, 3024, 3026, 3029, 3031, 3034, 3036, 3039, 3041, 3043, 3046, 3048, 3051, 3053,
	3056, 3058, 3060, 3063, 3065, 3068, 3070, 3072, 3075, 3077, 3080, 3082, 3084, 3087, 3089, 3092, 3094, 3096, 3099, 3101, 3104, 3106, 3108, 3111, 3113, 3115, 3118, 3120, 3122, 3125, 3127, 3129,
	3132, 3134, 3137, 3139, 3141, 3144, 3146, 3148, 3150, 3153, 3155, 3157, 3160, 3162, 3164, 3167, 3169, 3171, 3174, 3176, 3178, 3180, 3183, 3185, 3187, 3190, 3192, 3194, 3196, 3199, 3201, 3203,
	3205, 3208, 3210, 3212, 3214, 3217, 3219, 3221, 3223, 3226, 3228, 3230, 3232, 3234, 3237, 3239, 3241, 3243, 3245, 3248, 3250, 3252, 3254, 3256, 3259, 3261, 3263, 3265, 3267, 3269, 3272, 3274,
	3276, 3278, 3280, 3282, 3285, 3287, 3289, 3291, 3293, 3295, 3297, 3300, 3302, 3304, 3306, 3308, 3310, 3312, 3314, 3316, 3319, 3321, 3323, 3325, 3327, 3329, 3331, 3333, 3335, 3337, 3339, 3341,
	3344, 3346, 3348, 3350, 3352, 3354, 3356, 3358, 3360, 3362, 3364, 3366, 3368, 3370, 3372, 3374, 3376, 3378, 3380, 3382, 3384, 3386, 3388, 3390, 3392, 3394, 3396, 3398, 3400, 3402, 3404, 3406,
	3408, 3410, 3412, 3414, 3416, 3418, 3419, 3421, 3423, 3425, 3427, 3429, 3431, 3433, 3435, 3437, 3439, 3441, 3442, 3444, 3446, 3448, 3450, 3452, 3454, 3456, 3458, 3459, 3461, 3463, 3465, 3467,
	3469, 3471, 3472, 3474, 3476, 3478, 3480, 3482, 3483, 3485, 3487, 3489, 3491, 3492, 3494, 3496, 3498, 3500, 3501, 3503, 3505, 3507, 3509, 3510, 3512, 3514, 3516, 3517, 3519, 3521, 3523, 3524,
	3526, 3528, 3530, 3531, 3533, 3535, 3536, 3538, 3540, 3542, 3543, 3545, 3547, 3548, 3550, 3552, 3553, 3555, 3557, 3558, 3560, 3562, 3563, 3565, 3567, 3568, 3570, 3572, 3573, 3575, 3577, 3578,
	3580, 3581, 3583, 3585, 3586, 3588, 3589, 3591, 3593, 3594, 3596, 3597, 3599, 3601, 3602, 3604, 3605, 3607, 3608, 3610, 3611, 3613, 3615, 3616, 3618, 3619, 3621, 3622, 3624, 3625, 3627, 3628,
	3630, 3631, 3633, 3634, 3636, 3637, 3639, 3640, 3642, 3643, 3644, 3646, 3647, 3649, 3650, 3652, 3653, 3655, 3656, 3657, 3659, 3660, 3662, 3663, 3665, 3666, 3667, 3669, 3670, 3672, 3673, 3674,
	3676, 3677, 3678, 3680, 3681, 3682, 3684, 3685, 3687, 3688, 3689, 3691, 3692, 3693, 3694, 3696, 3697, 3698, 3700, 3701, 3702, 3704, 3705, 3706, 3707, 3709, 3710, 3711, 3713, 3714, 3715, 3716,
	3718, 3719, 3720, 3721, 3723, 3724, 3725, 3726, 3727, 3729, 3730, 3731, 3732, 3733, 3735, 3736, 3737, 3738, 3739, 3741, 3742, 3743, 3744, 3745, 3746, 3747, 3749, 3750, 3751, 3752, 3753, 3754,
	3755, 3756, 3758, 3759, 3760, 3761, 3762, 3763, 3764, 3765, 3766, 3767, 3768, 3770, 3771, 3772, 3773, 3774, 3775, 3776, 3777, 3778, 3779, 3780, 3781, 3782, 3783, 3784, 3785, 3786, 3787, 3788,
	3789, 3790, 3791, 3792, 3793, 3794, 3795, 3796, 3797, 3798, 3799, 3799, 3800, 3801, 3802, 3803, 3804, 3805, 3806, 3807, 3808, 3809, 3810, 3810, 3811, 3812, 3813, 3814, 3815, 3816, 3816, 3817,
	3818, 3819, 3820, 3821, 3822, 3822, 3823, 3824, 3825, 3826, 3826, 3827, 3828, 3829, 3830, 3830, 3831, 3832, 3833, 3833, 3834, 3835, 3836, 3837, 3837, 3838, 3839, 3839, 3840, 3841, 3842, 3842,
	3843, 3844, 3844, 3845, 3846, 3847, 3847, 3848, 3849, 3849, 3850, 3851, 3851, 3852, 3853, 3853, 3854, 3854, 3855, 3856, 3856, 3857, 3858, 3858, 3859, 3859, 3860, 3861, 3861, 3862, 3862, 3863,
	3863, 3864, 3865, 3865, 3866, 3866, 3867, 3867, 3868, 3868, 3869, 3869, 3870, 3871, 3871, 3872, 3872, 3873, 3873, 3874, 3874, 3874, 3875, 3875, 3876, 3876, 3877, 3877, 3878, 3878, 3879, 3879,
	3879, 3880, 3880, 3881, 3881, 3882, 3882, 3882, 3883, 3883, 3883, 3884, 3884, 3885, 3885, 3885, 3886, 3886, 3886, 3887, 3887, 3887, 3888, 3888, 3888, 3889, 3889, 3889, 3890, 3890, 3890, 3891,
	3891, 3891, 3891, 3892, 3892, 3892, 3892, 3893, 3893, 3893, 3893, 3894, 3894, 3894, 3894, 3895, 3895, 3895, 3895, 3895, 3896, 3896, 3896, 3896, 3896, 3897, 3897, 3897, 3897, 3897, 3897, 3898,
	3898, 3898, 3898, 3898, 3898, 3898, 3898, 3899, 3899, 3899, 3899, 3899, 3899, 3899, 3899, 3899, 3899, 3899, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900,
	3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3900, 3899, 3899, 3899, 3899, 3899, 3899, 3899, 3899, 3899, 3899, 3899, 3898, 3898, 3898, 3898, 3898, 3898,
	3898, 3898, 3897, 3897, 3897, 3897, 3897, 3897, 3896, 3896, 3896, 3896, 3896, 3895, 3895, 3895, 3895, 3895, 3894, 3894, 3894, 3894, 3893, 3893, 3893, 3893, 3892, 3892, 3892, 3892, 3891, 3891,
	3891, 3891, 3890, 3890, 3890, 3889, 3889, 3889, 3888, 3888, 3888, 3887, 3887, 3887, 3886, 3886, 3886, 3885, 3885, 3885, 3884, 3884, 3883, 3883, 3883, 3882, 3882, 3882, 3881, 3881, 3880, 3880,
	3879, 3879, 3879, 3878, 3878, 3877, 3877, 3876, 3876, 3875, 3875, 3874, 3874, 3874, 3873, 3873, 3872, 3872, 3871, 3871, 3870, 3869, 3869, 3868, 3868, 3867, 3867, 3866, 3866, 3865, 3865, 3864,
	3863, 3863, 3862, 3862, 3861, 3861, 3860, 3859, 3859, 3858, 3858, 3857, 3856, 3856, 3855, 3854, 3854, 3853, 3853, 3852, 3851, 3851, 3850, 3849, 3849, 3848, 3847, 3847, 3846, 3845, 3844, 3844,
	3843, 3842, 3842, 3841, 3840, 3839, 3839, 3838, 3837, 3837, 3836, 3835, 3834, 3833, 3833, 3832, 3831, 3830, 3830, 3829, 3828, 3827, 3826, 3826, 3825, 3824, 3823, 3822, 3822, 3821, 3820, 3819,
	3818, 3817, 3816, 3816, 3815, 3814, 3813, 3812, 3811, 3810, 3810, 3809, 3808, 3807, 3806, 3805, 3804, 3803, 3802, 3801, 3800, 3799, 3799, 3798, 3797, 3796, 3795, 3794, 3793, 3792, 3791, 3790,
	3789, 3788, 3787, 3786, 3785, 3784, 3783, 3782, 3781, 3780, 3779, 3778, 3777, 3776, 3775, 3774, 3773, 3772, 3771, 3770, 3768, 3767, 3766, 3765, 3764, 3763, 3762, 3761, 3760, 3759, 3758, 3756,
	3755, 3754, 3753, 3752, 3751, 3750, 3749, 3747, 3746, 3745, 3744, 3743, 3742, 3741, 3739, 3738, 3737, 3736, 3735, 3733, 3732, 3731, 3730, 3729, 3727, 3726, 3725, 3724, 3723, 3721, 3720, 3719,
	3718, 3716, 3715, 3714, 3713, 3711, 3710, 3709, 3707, 3706, 3705, 3704, 3702, 3701, 3700, 3698, 3697, 3696, 3694, 3693, 3692, 3691, 3689, 3688, 3687, 3685, 3684, 3682, 3681, 3680, 3678, 3677,
	3676, 3674, 3673, 3672, 3670, 3669, 3667, 3666, 3665, 3663, 3662, 3660, 3659, 3657, 3656, 3655, 3653, 3652, 3650, 3649, 3647, 3646, 3644, 3643, 3642, 3640, 3639, 3637, 3636, 3634, 3633, 3631,
	3630, 3628, 3627, 3625, 3624, 3622, 3621, 3619, 3618, 3616, 3615, 3613, 3611, 3610, 3608, 3607, 3605, 3604, 3602, 3601, 3599, 3597, 3596, 3594, 3593, 3591, 3589, 3588, 3586, 3585, 3583, 3581,
	3580, 3578, 3577, 3575, 3573, 3572, 3570, 3568, 3567, 3565, 3563, 3562, 3560, 3558, 3557, 3555, 3553, 3552, 3550, 3548, 3547, 3545, 3543, 3542, 3540, 3538, 3536, 3535, 3533, 3531, 3530, 3528,
	3526, 3524, 3523, 3521, 3519, 3517, 3516, 3514, 3512, 3510, 3509, 3507, 3505, 3503, 3501, 3500, 3498, 3496, 3494, 3492, 3491, 3489, 3487, 3485, 3483, 3482, 3480, 3478, 3476, 3474, 3472, 3471,
	3469, 3467, 3465, 3463, 3461, 3459, 3458, 3456, 3454, 3452, 3450, 3448, 3446, 3444, 3442, 3441, 3439, 3437, 3435, 3433, 3431, 3429, 3427, 3425, 3423, 3421, 3419, 3418, 3416, 3414, 3412, 3410,
	3408, 3406, 3404, 3402, 3400, 3398, 3396, 3394, 3392, 3390, 3388, 3386, 3384, 3382, 3380, 3378, 3376, 3374, 3372, 3370, 3368, 3366, 3364, 3362, 3360, 3358, 3356, 3354, 3352, 3350, 3348, 3346,
	3344, 3341, 3339, 3337, 3335, 3333, 3331, 3329, 3327, 3325, 3323, 3321, 3319, 3316, 3314, 3312, 3310, 3308, 3306, 3304, 3302, 3300, 3297, 3295, 3293, 3291, 3289, 3287, 3285, 3282, 3280, 3278,
	3276, 3274, 3272, 3269, 3267, 3265, 3263, 3261, 3259, 3256, 3254, 3252, 3250, 3248, 3245, 3243, 3241, 3239, 3237, 3234, 3232, 3230, 3228, 3226, 3223, 3221, 3219, 3217, 3214, 3212, 3210, 3208,
	3205, 3203, 3201, 3199, 3196, 3194, 3192, 3190, 3187, 3185, 3183, 3180, 3178, 3176, 3174, 3171, 3169, 3167, 3164, 3162, 3160, 3157, 3155, 3153, 3150, 3148, 3146, 3144, 3141, 3139, 3137, 3134,
	3132, 3129, 3127, 3125, 3122, 3120, 3118, 3115, 3113, 3111, 3108, 3106, 3104, 3101, 3099, 3096, 3094, 3092, 3089, 3087, 3084, 3082, 3080, 3077, 3075, 3072, 3070, 3068, 3065, 3063, 3060, 3058,
	3056, 3053, 3051, 3048, 3046, 3043, 3041, 3039, 3036, 3034, 3031, 3029, 3026, 3024, 3021, 3019, 3016, 3014, 3012, 3009, 3007, 3004, 3002, 2999, 2997, 2994, 2992, 2989, 2987, 2984, 2982, 2979,
	2977, 2974, 2972, 2969, 2967, 2964, 2962, 2959, 2957, 2954, 2952, 2949, 2947, 2944, 2942, 2939, 2937, 2934, 2931, 2929, 2926, 2924, 2921, 2919, 2916, 2914, 2911, 2908, 2906, 2903, 2901, 2898,
	2896, 2893, 2891, 2888, 2885, 2883, 2880, 2878, 2875, 2872, 2870, 2867, 2865, 2862, 2859, 2857, 2854, 2852, 2849, 2846, 2844, 2841, 2839, 2836, 2833, 2831, 2828, 2826, 2823, 2820, 2818, 2815,
	2812, 2810, 2807, 2804, 2802, 2799, 2797, 2794, 2791, 2789, 2786, 2783, 2781, 2778, 2775, 2773, 2770, 2767, 2765, 2762, 2759, 2757, 2754, 2751, 2749, 2746, 2743, 2741, 2738, 2735, 2732, 2730,
	2727, 2724, 2722, 2719, 2716, 2714, 2711, 2708, 2706, 2703, 2700, 2697, 2695, 2692, 2689, 2687, 2684, 2681, 2678, 2676, 2673, 2670, 2667, 2665, 2662, 2659, 2657, 2654, 2651, 2648, 2646, 2643,
	2640, 2637, 2635, 2632, 2629, 2626, 2624, 2621, 2618, 2615, 2613, 2610, 2607, 2604, 2602, 2599, 2596, 2593, 2590, 2588, 2585, 2582, 2579, 2577, 2574, 2571, 2568, 2565, 2563, 2560, 2557, 2554,
	2552, 2549, 2546, 2543, 2540, 2538, 2535, 2532, 2529, 2526, 2524, 2521, 2518, 2515, 2512, 2510, 2507, 2504, 2501, 2498, 2496, 2493, 2490, 2487, 2484, 2481, 2479, 2476, 2473, 2470, 2467, 2464,
	2462, 2459, 2456, 2453, 2450, 2448, 2445, 2442, 2439, 2436, 2433, 2430, 2428, 2425, 2422, 2419, 2416, 2413, 2411, 2408, 2405, 2402, 2399, 2396, 2394, 2391, 2388, 2385, 2382, 2379, 2376, 2374,
	2371, 2368, 2365, 2362, 2359, 2356, 2354, 2351, 2348, 2345, 2342, 2339, 2336, 2333, 2331, 2328, 2325, 2322, 2319, 2316, 2313, 2310, 2308, 2305, 2302, 2299, 2296, 2293, 2290, 2287, 2285, 2282,
	2279, 2276, 2273, 2270, 2267, 2264, 2261, 2259, 2256, 2253, 2250, 2247, 2244, 2241, 2238, 2235, 2233, 2230, 2227, 2224, 2221, 2218, 2215, 2212, 2209, 2207, 2204, 2201, 2198, 2195, 2192, 2189,
	2186, 2183, 2180, 2178, 2175, 2172, 2169, 2166, 2163, 2160, 2157, 2154, 2151, 2148, 2146, 2143, 2140, 2137, 2134, 2131, 2128, 2125, 2122, 2119, 2117, 2114, 2111, 2108, 2105, 2102, 2099, 2096,
	2093, 2090, 2087, 2084, 2082, 2079, 2076, 2073, 2070, 2067, 2064, 2061, 2058, 2055, 2052, 2050, 2047, 2044, 2041, 2038, 2035, 2032, 2029, 2026, 2023, 2020, 2017, 2015, 2012, 2009, 2006, 2003,
	2000, 1997, 1994, 1991, 1988, 1985, 1983, 1980, 1977, 1974, 1971, 1968, 1965, 1962, 1959, 1956, 1953, 1950, 1948, 1945, 1942, 1939, 1936, 1933, 1930, 1927, 1924, 1921, 1918, 1916, 1913, 1910,
	1907, 1904, 1901, 1898, 1895, 1892, 1889, 1886, 1883, 1881, 1878, 1875, 1872, 1869, 1866, 1863, 1860, 1857, 1854, 1852, 1849, 1846, 1843, 1840, 1837, 1834, 1831, 1828, 1825, 1822, 1820, 1817,
	1814, 1811, 1808, 1805, 1802, 1799, 1796, 1793, 1791, 1788, 1785, 1782, 1779, 1776, 1773, 1770, 1767, 1765, 1762, 1759, 1756, 1753, 1750, 1747, 1744, 1741, 1739, 1736, 1733, 1730, 1727, 1724,
	1721, 1718, 1715, 1713, 1710, 1707, 1704, 1701, 1698, 1695, 1692, 1690, 1687, 1684, 1681, 1678, 1675, 1672, 1669, 1667, 1664, 1661, 1658, 1655, 1652, 1649, 1646, 1644, 1641, 1638, 1635, 1632,
	1629, 1626, 1624, 1621, 1618, 1615, 1612, 1609, 1606, 1604, 1601, 1598, 1595, 1592, 1589, 1587, 1584, 1581, 1578, 1575, 1572, 1570, 1567, 1564, 1561, 1558, 1555, 1552, 1550, 1547, 1544, 1541,
	1538, 1536, 1533, 1530, 1527, 1524, 1521, 1519, 1516, 1513, 1510, 1507, 1504, 1502, 1499, 1496, 1493, 1490, 1488, 1485, 1482, 1479, 1476, 1474, 1471, 1468, 1465, 1462, 1460, 1457, 1454, 1451,
	1448, 1446, 1443, 1440, 1437, 1435, 1432, 1429, 1426, 1423, 1421, 1418, 1415, 1412, 1410, 1407, 1404, 1401, 1398, 1396, 1393, 1390, 1387, 1385, 1382, 1379, 1376, 1374, 1371, 1368, 1365, 1363,
	1360, 1357, 1354, 1352, 1349, 1346, 1343, 1341, 1338, 1335, 1333, 1330, 1327, 1324, 1322, 1319, 1316, 1313, 1311, 1308, 1305, 1303, 1300, 1297, 1294, 1292, 1289, 1286, 1284, 1281, 1278, 1276,
	1273, 1270, 1268, 1265, 1262, 1259, 1257, 1254, 1251, 1249, 1246, 1243, 1241, 1238, 1235, 1233, 1230, 1227, 1225, 1222, 1219, 1217, 1214, 1211, 1209, 1206, 1203, 1201, 1198, 1196, 1193, 1190,
	1188, 1185, 1182, 1180, 1177, 1174, 1172, 1169, 1167, 1164, 1161, 1159, 1156, 1154, 1151, 1148, 1146, 1143, 1141, 1138, 1135, 1133, 1130, 1128, 1125, 1122, 1120, 1117, 1115, 1112, 1109, 1107,
	1104, 1102, 1099, 1097, 1094, 1092, 1089, 1086, 1084, 1081, 1079, 1076, 1074, 1071, 1069, 1066, 1063, 1061, 1058, 1056, 1053, 1051, 1048, 1046, 1043, 1041, 1038, 1036, 1033, 1031, 1028, 1026,
	1023, 1021, 1018, 1016, 1013, 1011, 1008, 1006, 1003, 1001, 998, 996, 993, 991, 988, 986, 984, 981, 979, 976, 974, 971, 969, 966, 964, 961, 959, 957, 954, 952, 949, 947,
	944, 942, 940, 937, 935, 932, 930, 928, 925, 923, 920, 918, 916, 913, 911, 908, 906, 904, 901, 899, 896, 894, 892, 889, 887, 885, 882, 880, 878, 875, 873, 871,
	868, 866, 863, 861, 859, 856, 854, 852, 850, 847, 845, 843, 840, 838, 836, 833, 831, 829, 826, 824, 822, 820, 817, 815, 813, 810, 808, 806, 804, 801, 799, 797,
	795, 792, 790, 788, 786, 783, 781, 779, 777, 774, 772, 770, 768, 766, 763, 761, 759, 757, 755, 752, 750, 748, 746, 744, 741, 739, 737, 735, 733, 731, 728, 726,
	724, 722, 720, 718, 715, 713, 711, 709, 707, 705, 703, 700, 698, 696, 694, 692, 690, 688, 686, 684, 681, 679, 677, 675, 673, 671, 669, 667, 665, 663, 661, 659,
	656, 654, 652, 650, 648, 646, 644, 642, 640, 638, 636, 634, 632, 630, 628, 626, 624, 622, 620, 618, 616, 614, 612, 610, 608, 606, 604, 602, 600, 598, 596, 594,
	592, 590, 588, 586, 584, 582, 581, 579, 577, 575, 573, 571, 569, 567, 565, 563, 561, 559, 558, 556, 554, 552, 550, 548, 546, 544, 542, 541, 539, 537, 535, 533,
	531, 529, 528, 526, 524, 522, 520, 518, 517, 515, 513, 511, 509, 508, 506, 504, 502, 500, 499, 497, 495, 493, 491, 490, 488, 486, 484, 483, 481, 479, 477, 476,
	474, 472, 470, 469, 467, 465, 464, 462, 460, 458, 457, 455, 453, 452, 450, 448, 447, 445, 443, 442, 440, 438, 437, 435, 433, 432, 430, 428, 427, 425, 423, 422,
	420, 419, 417, 415, 414, 412, 411, 409, 407, 406, 404, 403, 401, 399, 398, 396, 395, 393, 392, 390, 389, 387, 385, 384, 382, 381, 379, 378, 376, 375, 373, 372,
	370, 369, 367, 366, 364, 363, 361, 360, 358, 357, 356, 354, 353, 351, 350, 348, 347, 345, 344, 343, 341, 340, 338, 337, 335, 334, 333, 331, 330, 328, 327, 326,
	324, 323, 322, 320, 319, 318, 316, 315, 313, 312, 311, 309, 308, 307, 306, 304, 303, 302, 300, 299, 298, 296, 295, 294, 293, 291, 290, 289, 287, 286, 285, 284,
	282, 281, 280, 279, 277, 276, 275, 274, 273, 271, 270, 269, 268, 267, 265, 264, 263, 262, 261, 259, 258, 257, 256, 255, 254, 253, 251, 250, 249, 248, 247, 246,
	245, 244, 242, 241, 240, 239, 238, 237, 236, 235, 234, 233, 232, 230, 229, 228, 227, 226, 225, 224, 223, 222, 221, 220, 219, 218, 217, 216, 215, 214, 213, 212,
	211, 210, 209, 208, 207, 206, 205, 204, 203, 202, 201, 201, 200, 199, 198, 197, 196, 195, 194, 193, 192, 191, 190, 190, 189, 188, 187, 186, 185, 184, 184, 183,
	182, 181, 180, 179, 178, 178, 177, 176, 175, 174, 174, 173, 172, 171, 170, 170, 169, 168, 167, 167, 166, 165, 164, 163, 163, 162, 161, 161, 160, 159, 158, 158,
	157, 156, 156, 155, 154, 153, 153, 152, 151, 151, 150, 149, 149, 148, 147, 147, 146, 146, 145, 144, 144, 143, 142, 142, 141, 141, 140, 139, 139, 138, 138, 137,
	137, 136, 135, 135, 134, 134, 133, 133, 132, 132, 131, 131, 130, 129, 129, 128, 128, 127, 127, 126, 126, 126, 125, 125, 124, 124, 123, 123, 122, 122, 121, 121,
	121, 120, 120, 119, 119, 118, 118, 118, 117, 117, 117, 116, 116, 115, 115, 115, 114, 114, 114, 113, 113, 113, 112, 112, 112, 111, 111, 111, 110, 110, 110, 109,
	109, 109, 109, 108, 108, 108, 108, 107, 107, 107, 107, 106, 106, 106, 106, 105, 105, 105, 105, 105, 104, 104, 104, 104, 104, 103, 103, 103, 103, 103, 103, 102,
	102, 102, 102, 102, 102, 102, 102, 101, 101, 101, 101, 101, 101, 101, 101, 101, 101, 101, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 101, 101, 101, 101, 101, 101, 101, 101, 101, 101, 101, 102, 102, 102, 102, 102, 102,
	102, 102, 103, 103, 103, 103, 103, 103, 104, 104, 104, 104, 104, 105, 105, 105, 105, 105, 106, 106, 106, 106, 107, 107, 107, 107, 108, 108, 108, 108, 109, 109,
	109, 109, 110, 110, 110, 111, 111, 111, 112, 112, 112, 113, 113, 113, 114, 114, 114, 115, 115, 115, 116, 116, 117, 117, 117, 118, 118, 118, 119, 119, 120, 120,
	121, 121, 121, 122, 122, 123, 123, 124, 124, 125, 125, 126, 126, 126, 127, 127, 128, 128, 129, 129, 130, 131, 131, 132, 132, 133, 133, 134, 134, 135, 135, 136,
	137, 137, 138, 138, 139, 139, 140, 141, 141, 142, 142, 143, 144, 144, 145, 146, 146, 147, 147, 148, 149, 149, 150, 151, 151, 152, 153, 153, 154, 155, 156, 156,
	157, 158, 158, 159, 160, 161, 161, 162, 163, 163, 164, 165, 166, 167, 167, 168, 169, 170, 170, 171, 172, 173, 174, 174, 175, 176, 177, 178, 178, 179, 180, 181,
	182, 183, 184, 184, 185, 186, 187, 188, 189, 190, 190, 191, 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 201, 202, 203, 204, 205, 206, 207, 208, 209, 210,
	211, 212, 213, 214, 215, 216, 217, 218, 219, 220, 221, 222, 223, 224, 225, 226, 227, 228, 229, 230, 232, 233, 234, 235, 236, 237, 238, 239, 240, 241, 242, 244,
	245, 246, 247, 248, 249, 250, 251, 253, 254, 255, 256, 257, 258, 259, 261, 262, 263, 264, 265, 267, 268, 269, 270, 271, 273, 274, 275, 276, 277, 279, 280, 281,
	282, 284, 285, 286, 287, 289, 290, 291, 293, 294, 295, 296, 298, 299, 300, 302, 303, 304, 306, 307, 308, 309, 311, 312, 313, 315, 316, 318, 319, 320, 322, 323,
	324, 326, 327, 328, 330, 331, 333, 334, 335, 337, 338, 340, 341, 343, 344, 345, 347, 348, 350, 351, 353, 354, 356, 357, 358, 360, 361, 363, 364, 366, 367, 369,
	370, 372, 373, 375, 376, 378, 379, 381, 382, 384, 385, 387, 389, 390, 392, 393, 395, 396, 398, 399, 401, 403, 404, 406, 407, 409, 411, 412, 414, 415, 417, 419,
	420, 422, 423, 425, 427, 428, 430, 432, 433, 435, 437, 438, 440, 442, 443, 445, 447, 448, 450, 452, 453, 455, 457, 458, 460, 462, 464, 465, 467, 469, 470, 472,
	474, 476, 477, 479, 481, 483, 484, 486, 488, 490, 491, 493, 495, 497, 499, 500, 502, 504, 506, 508, 509, 511, 513, 515, 517, 518, 520, 522, 524, 526, 528, 529,
	531, 533, 535, 537, 539, 541, 542, 544, 546, 548, 550, 552, 554, 556, 558, 559, 561, 563, 565, 567, 569, 571, 573, 575, 577, 579, 581, 582, 584, 586, 588, 590,
	592, 594, 596, 598, 600, 602, 604, 606, 608, 610, 612, 614, 616, 618, 620, 622, 624, 626, 628, 630, 632, 634, 636, 638, 640, 642, 644, 646, 648, 650, 652, 654,
	656, 659, 661, 663, 665, 667, 669, 671, 673, 675, 677, 679, 681, 684, 686, 688, 690, 692, 694, 696, 698, 700, 703, 705, 707, 709, 711, 713, 715, 718, 720, 722,
	724, 726, 728, 731, 733, 735, 737, 739, 741, 744, 746, 748, 750, 752, 755, 757, 759, 761, 763, 766, 768, 770, 772, 774, 777, 779, 781, 783, 786, 788, 790, 792,
	795, 797, 799, 801, 804, 806, 808, 810, 813, 815, 817, 820, 822, 824, 826, 829, 831, 833, 836, 838, 840, 843, 845, 847, 850, 852, 854, 856, 859, 861, 863, 866,
	868, 871, 873, 875, 878, 880, 882, 885, 887, 889, 892, 894, 896, 899, 901, 904, 906, 908, 911, 913, 916, 918, 920, 923, 925, 928, 930, 932, 935, 937, 940, 942,
	944, 947, 949, 952, 954, 957, 959, 961, 964, 966, 969, 971, 974, 976, 979, 981, 984, 986, 988, 991, 993, 996, 998, 1001, 1003, 1006, 1008, 1011, 1013, 1016, 1018, 1021,
	1023, 1026, 1028, 1031, 1033, 1036, 1038, 1041, 1043, 1046, 1048, 1051, 1053, 1056, 1058, 1061, 1063, 1066, 1069, 1071, 1074, 1076, 1079, 1081, 1084, 1086, 1089, 1092, 1094, 1097, 1099, 1102,
	1104, 1107, 1109, 1112, 1115, 1117, 1120, 1122, 1125, 1128, 1130, 1133, 1135, 1138, 1141, 1143, 1146, 1148, 1151, 1154, 1156, 1159, 1161, 1164, 1167, 1169, 1172, 1174, 1177, 1180, 1182, 1185,
	1188, 1190, 1193, 1196, 1198, 1201, 1203, 1206, 1209, 1211, 1214, 1217, 1219, 1222, 1225, 1227, 1230, 1233, 1235, 1238, 1241, 1243, 1246, 1249, 1251, 1254, 1257, 1259, 1262, 1265, 1268, 1270,
	1273, 1276, 1278, 1281, 1284, 1286, 1289, 1292, 1294, 1297, 1300, 1303, 1305, 1308, 1311, 1313, 1316, 1319, 1322, 1324, 1327, 1330, 1333, 1335, 1338, 1341, 1343, 1346, 1349, 1352, 1354, 1357,
	1360, 1363, 1365, 1368, 1371, 1374, 1376, 1379, 1382, 1385, 1387, 1390, 1393, 1396, 1398, 1401, 1404, 1407, 1410, 1412, 1415, 1418, 1421, 1423, 1426, 1429, 1432, 1435, 1437, 1440, 1443, 1446,
	1448, 1451, 1454, 1457, 1460, 1462, 1465, 1468, 1471, 1474, 1476, 1479, 1482, 1485, 1488, 1490, 1493, 1496, 1499, 1502, 1504, 1507, 1510, 1513, 1516, 1519, 1521, 1524, 1527, 1530, 1533, 1536,
	1538, 1541, 1544, 1547, 1550, 1552, 1555, 1558, 1561, 1564, 1567, 1570, 1572, 1575, 1578, 1581, 1584, 1587, 1589, 1592, 1595, 1598, 1601, 1604, 1606, 1609, 1612, 1615, 1618, 1621, 1624, 1626,
	1629, 1632, 1635, 1638, 1641, 1644, 1646, 1649, 1652, 1655, 1658, 1661, 1664, 1667, 1669, 1672, 1675, 1678, 1681, 1684, 1687, 1690, 1692, 1695, 1698, 1701, 1704, 1707, 1710, 1713, 1715, 1718,
	1721, 1724, 1727, 1730, 1733, 1736, 1739, 1741, 1744, 1747, 1750, 1753, 1756, 1759, 1762, 1765, 1767, 1770, 1773, 1776, 1779, 1782, 1785, 1788, 1791, 1793, 1796, 1799, 1802, 1805, 1808, 1811,
	1814, 1817, 1820, 1822, 1825, 1828, 1831, 1834, 1837, 1840, 1843, 1846, 1849, 1852, 1854, 1857, 1860, 1863, 1866, 1869, 1872, 1875, 1878, 1881, 1883, 1886, 1889, 1892, 1895, 1898, 1901, 1904,
	1907, 1910, 1913, 1916, 1918, 1921, 1924, 1927, 1930, 1933, 1936, 1939, 1942, 1945, 1948, 1950, 1953, 1956, 1959, 1962, 1965, 1968, 1971, 1974, 1977, 1980, 1983, 1985, 1988, 1991, 1994, 1997};
const char wavheader[44] = {0x52, 0x49, 0x46, 0x46,
							0xFF, 0xFF, 0xFF, 0xFF,
							0x57, 0x41, 0x56, 0x45,
							0x66, 0x6d, 0x74, 0x20,
							0x10, 0x00, 0x00, 0x00,
							0x01, 0x00,
							0x02, 0x00,
							0x80, 0x3E, 0x00, 0x00,
							0x0, 0xFA, 0x00, 0x00,
							0x04, 0x00,
							0x10, 0x00,
							0x64, 0x61, 0x74, 0x61,
							0xFF, 0xFF, 0xFF, 0xFF};
const char toneheader[44] = {0x52, 0x49, 0x46, 0x46,
							 0xFF, 0xFF, 0xFF, 0xFF,
							 0x57, 0x41, 0x56, 0x45,
							 0x66, 0x6d, 0x74, 0x20,
							 0x10, 0x00, 0x00, 0x00,
							 0x01, 0x00,
							 0x02, 0x00,
							 0x44, 0xAC, 0x00, 0x00,
							 0x10, 0xB1, 0x02, 0x00,
							 0x04, 0x00,
							 0x10, 0x00,
							 0x64, 0x61, 0x74, 0x61,
							 0xFF, 0xFF, 0xFF, 0xFF};

#define VOL_RAMP_INTERVAL 11 // step global volume once per ~0.5ms (11 samples at 44100Hz)
static inline void iconvert(uint16_t *ibuff, int16_t *sbuff, int count)
{
	int i;
	int ramp = 0;
	for (i = 0; i < (count); i += 2)
	{
		if (++ramp >= VOL_RAMP_INTERVAL)
		{
			ramp = 0;
			if (vol_left < vol_target_left)
				vol_left++;
			else if (vol_left > vol_target_left)
				vol_left--;
			if (vol_right < vol_target_right)
				vol_right++;
			else if (vol_right > vol_target_right)
				vol_right--;
		}
		ibuff[i] = (uint16_t)((((int)sbuff[i] * mapping[vol_left] / 2000 + 32768)) >> 4);
		ibuff[i + 1] = (uint16_t)((((int)sbuff[i + 1] * mapping[vol_right] / 2000 + 32768)) >> 4);
	}
}
static inline void i2sconvert(int16_t *fbuff, int16_t *sbuff, int count)
{
	int i;
	int ramp = 0;
	for (i = 0; i < (count); i += 2)
	{
		if (++ramp >= VOL_RAMP_INTERVAL)
		{
			ramp = 0;
			if (vol_left < vol_target_left)
				vol_left++;
			else if (vol_left > vol_target_left)
				vol_left--;
			if (vol_right < vol_target_right)
				vol_right++;
			else if (vol_right > vol_target_right)
				vol_right--;
		}
		sbuff[i] = (int16_t)((int)(fbuff[i]) * mapping[vol_left] / 2048);
		sbuff[i + 1] = (int16_t)((int)(fbuff[i + 1]) * mapping[vol_right] / 2048);
	}
}
#ifdef LOADER
#include "Loader.h"
/* A loadable program's sound (docs/Loader_Plan.md 4.8): a 16-bit stereo stream that the program's fill makes, played
   through the two swing buffers as PLAY ARRAY's. Each time the wrap interrupt moves to the other buffer it pends
   AppSoundIRQ (advance_swing_buffer, SDCard.c), a spare interrupt at the lowest priority, whose handler has fill make
   the buffer that has just played and converts it, as checkWAVinput does for PLAY ARRAY. While it plays the wrap
   interrupt is raised above that one (the plan's D8): a fill that is late makes the buffer playing play again, it
   never holds up the output. fill runs from the program's code in the PSRAM, on the main stack: a flash write has
   the interrupts off. */
#define APP_FRAMES 1024 /* a buffer: 23 ms */
int AppSoundIRQ = -1;	/* claimed the first time */
static void (*volatile AppFill)(int16_t *buf, uint32_t frames);
static volatile int AppHeld; /* audio_lock: fill held off (kept across audio_start, as the CMM2's BASEPRI) */
static void AppSoundMake(int b)
{ // buffer b (1 or 2) made by the program and converted for the output
	int16_t *p = b == 1 ? g_buff1 : g_buff2;
	AppFill(p, APP_FRAMES);
	if (AUDIO_SIGNED16)
		i2sconvert(p, p, APP_FRAMES * 2);
	else
		iconvert((uint16_t *)p, p, APP_FRAMES * 2);
	bcount[b] = APP_FRAMES * 2;
}
static void AppSoundRefill(void)
{
	int s = swingbuf; // the buffer playing: the other one is made
	if (CurrentlyPlaying < P_APP || AppFill == NULL || s == 0 || s == nextbuf)
		return;
	AppSoundMake(3 - s);
	nextbuf = s; // (s, not swingbuf read again: if the wrap interrupt has moved on meanwhile, it has pended this again)
}
/* the rate in Hz, or -1 no output for it (no OPTION AUDIO, a VS1053), -2 sound already playing, -3 no room. as: P_APP, or P_TTS */
int AppSoundBegin(void (*fill)(int16_t *buf, uint32_t frames), int as)
{
	/* (with OPTION AUDIO BLUETOOTH the speaker's encoder takes the samples, bt_audio_pull: it steps the same two
	   buffers, so it pends the refill as the wrap interrupt does) */
	if (fill == NULL || !AUDIO_CONFIGURED || AUDIO_USES_VS1053)
		return -1;
	if (CurrentlyPlaying != P_NOTHING && CurrentlyPlaying != P_STOP)
		return -2;
	if (AppSoundIRQ < 0)
	{
		if ((AppSoundIRQ = user_irq_claim_unused(false)) < 0)
			return -3;
		irq_set_exclusive_handler(AppSoundIRQ, AppSoundRefill);
		irq_set_priority(AppSoundIRQ, PICO_LOWEST_IRQ_PRIORITY);
	}
	FreeMemorySafe((void **)&sbuff1);
	FreeMemorySafe((void **)&sbuff2);
	sbuff1 = GetSRAMMemoryNull(APP_FRAMES * 4); // (in the SRAM: the wrap interrupt reads them, a sample at a time)
	sbuff2 = GetSRAMMemoryNull(APP_FRAMES * 4);
	if (sbuff1 == NULL || sbuff2 == NULL)
	{
		FreeMemorySafe((void **)&sbuff1);
		FreeMemorySafe((void **)&sbuff2);
		return -3;
	}
	ubuff1 = (uint16_t *)sbuff1;
	ubuff2 = (uint16_t *)sbuff2;
	g_buff1 = (int16_t *)sbuff1;
	g_buff2 = (int16_t *)sbuff2;
	mono = 0;
	WAVInterrupt = NULL; // (a finished earlier sound's BASIC interrupt must not fire when this ends)
	audiorepeat = 1;
	setrate(44100);
	AppFill = fill;
	playreadcomplete = 0;
	AppSoundMake(1); // both made before it starts: nothing to make until the first has played
	AppSoundMake(2);
	swingbuf = 1;
	nextbuf = 1;
	ppos = 0;
	CurrentlyPlaying = as;
	irq_set_priority(PWM_IRQ_WRAP, PICO_LOWEST_IRQ_PRIORITY - 0x10); // (D8: above the refill)
	irq_clear(AppSoundIRQ);
	irq_set_enabled(AppSoundIRQ, !AppHeld);
	pwm_set_irq0_enabled(AUDIO_SLICE, true);
	pwm_set_enabled(AUDIO_SLICE, true);
	if (AUDIO_SIGNED16)
		return 44100; // (I2S: the PIO's clock divider makes it)
#ifdef PICOMITEPICOCALC
	if (AudioTwice)
		return (int)((Option.CPU_Speed * 1000u) / (2u * (AUDIO_WRAP + 1u))); // (a sample every second wrap)
#endif
	return (int)((Option.CPU_Speed * 1000u) / (AUDIO_WRAP + 1u)); // (PWM: a sample each wrap)
}
int AppSoundStart(void (*fill)(int16_t *buf, uint32_t frames))
{
	return AppSoundBegin(fill, P_APP);
}
void AppSoundStop(void)
{
	if (CurrentlyPlaying == P_APP) // (not PLAY TTS's: a USER module that ends may leave it speaking)
		CloseAudio(1);			   // (the wrap interrupt stopped, the buffers freed)
}
/* the refills stopped, before the wrap interrupt is (StopAudio) */
static void AppSoundOff(void)
{
	irq_set_enabled(AppSoundIRQ, false);
	irq_clear(AppSoundIRQ);
	AppFill = NULL;
	irq_set_priority(PWM_IRQ_WRAP, PICO_LOWEST_IRQ_PRIORITY); // (BASIC's PLAY's)
	if (CurrentlyPlaying != P_APP)
		TTSStopped();
}
/* PLAY TTS has said all it had, and the two buffers have been heard: the end, as audio_checks makes a WAV file's */
void AppSoundEnd(void)
{
	playreadcomplete = 1;
	bcount[1] = bcount[2] = 0;
	audio_checks();
}
void AppSoundHold(int hold)
{
	AppHeld = hold;
	if (AppSoundIRQ < 0)
		return;
	irq_set_enabled(AppSoundIRQ, !hold && AppFill != NULL);
	__dsb();
	__isb();
}
#endif

// PLAY BBC: fill swing buffer idx (1 or 2) from the BBC engine (AudioBBC.c) and
// shape it for the output, as the PLAY TONE branches do inline.  One copy of the
// converters for the three call sites (the priming and both refill paths).
static void MIPS16 __attribute__((noinline)) fillBBCSwing(int idx)
{
	char *sb = (idx == 1) ? sbuff1 : sbuff2;
	if (AUDIO_USES_VS1053)
		bcount[idx] = fillBBCBuffer(sb, BBC_BUFFER_SIZE) * 2; // bytes for VS1053
	else
	{
		bcount[idx] = fillBBCBuffer(sb, BBC_BUFFER_SIZE);
		if (AUDIO_SIGNED16)
			i2sconvert((int16_t *)sb, (int16_t *)sb, bcount[idx]);
		else
			iconvert((uint16_t *)sb, (int16_t *)sb, bcount[idx]);
	}
	wav_filesize = bcount[idx];
}

size_t __not_in_flash_func(onRead)(void *userdata, char *pBufferOut, size_t bytesToRead)
{
	unsigned int nbr;
	FileGetData(WAV_fnbr, pBufferOut, bytesToRead, &nbr);
	return nbr;
}
drwav_bool32 onSeek(void *userdata, int offset, drwav_seek_origin origin)
{
	if (filesource[WAV_fnbr] == FATFSFILE)
	{
		if (origin == drwav_seek_origin_start)
			FSerror = f_lseek(FileTable[WAV_fnbr].fptr, offset);
		else
			FSerror = f_lseek(FileTable[WAV_fnbr].fptr, FileTable[WAV_fnbr].fptr->fptr + offset);
	}
	else
	{
		if (origin == drwav_seek_origin_start)
			FSerror = lfs_file_seek(&lfs, FileTable[WAV_fnbr].lfsptr, offset, LFS_SEEK_SET);
		else
			FSerror = lfs_file_seek(&lfs, FileTable[WAV_fnbr].lfsptr, offset, LFS_SEEK_CUR);
	}
	return 1;
}

/* The wrap interrupt stopped, a sound that is heard faded out first (#169): the interrupt plays on for AUDIO_FADE_US
   while its level goes to nothing (on_pwm_wrap), not cut where it is, a click (PLAY SAMPLE's next note cut the last
   one off in its release: a "tut" before each). Not with Bluetooth: bt_audio_pull decays by itself. The wait is timed,
   so where the interrupt cannot run meanwhile (or feeds a VS1053) the stop is only that much later */
static void __attribute__((noinline)) AudioStopInterrupt(void)
{
	if (!AUDIO_BLUETOOTH && (pwm_hw->inte & (1u << AUDIO_SLICE)))
		for (int i = 1; i <= 64; i++) // its level down a 64th at a time
		{
			AudioFade = i;
			uSec(AUDIO_FADE_US / 64);
		}
	pwm_set_irq0_enabled(AUDIO_SLICE, false);
	AudioFade = 0;
}
void CloseAudio(int all)
{
#ifdef rp2350
	if (!PSRAMsize)
#endif
		modbuff = (ModBuffSize ? (char *)(XIP_BASE + ModBuffStart) : NULL);
	int was_playing = CurrentlyPlaying;
	StopAudio(); // (first: a sound heard fades out while its buffers are there)
	if (!AUDIO_SIGNED16)
	{
		bcount[1] = bcount[2] = wav_filesize = 0;
		swingbuf = nextbuf = playreadcomplete = 0;
	}
	vol_left = vol_target_left;
	vol_right = vol_target_right;
	if (CurrentlyPlaying == P_WAVOPEN)
		CurrentlyPlaying = P_NOTHING;
	ForceFileClose(WAV_fnbr);
	FreeMemorySafe((void **)&sbuff1);
	FreeMemorySafe((void **)&sbuff2);
	FreeMemorySafe((void **)&noisetable);
	// FreeMemorySafe((void **)&usertable);
	usertable = NULL;
	FreeMemorySafe((void **)&mcontext);
	if (all)
	{
		FreeMemorySafe((void **)&alist);
		trackstoplay = 0;
		trackplaying = 0;
	}
	memset(WAVfilename, 0, sizeof(WAVfilename));
	WAVcomplete = true;
	if (WAVInterrupt != NULL) IntSignal();
	FSerror = 0;
	if (was_playing == P_FLAC || was_playing == P_PAUSE_FLAC)
		FreeMemorySafe((void **)&myflac);
	if (was_playing == P_WAV || was_playing == P_PAUSE_WAV)
		FreeMemorySafe((void **)&mywav);
#ifdef rp2350
	if ((was_playing == P_MP3 || was_playing == P_PAUSE_MP3) && (Option.AUDIO_L || AUDIO_SIGNED16 || Option.AUDIO_MOSI_PIN))
	{
		drmp3_uninit(mymp3);
		FreeMemorySafe((void **)&mymp3);
	}
	if (PSRAMsize && (was_playing == P_MOD || was_playing == P_PAUSE_MOD))
		FreeMemorySafe((void **)&modbuff);
#endif
	BBCSoundReset();
	int i;
	for (i = 0; i < MAXSOUNDS; i++)
	{
		sound_PhaseM_left[i] = 0;
		sound_PhaseM_right[i] = 0;
		sound_PhaseAC_left[i] = 0;
		sound_PhaseAC_right[i] = 0;
		sound_mode_left[i] = (uint16_t *)nulltable;
		sound_mode_right[i] = (uint16_t *)nulltable;
		sound_v_target_left[i] = sound_v_left[i];
		sound_v_target_right[i] = sound_v_right[i];
	}
	if (XDCS != -1)
	{
#if !defined(NOVS1053)
		VS1053reset(XRST);
#endif
		XDCS = XCS = DREQ = XRST = -1;
		midienabled = 0;
		streamsize = 0;
		streamwritepointer = NULL;
		streamreadpointer = NULL;
		streambuffer = NULL;
	}
	setrate(-1);
	return;
}
int AudioCurrentRate = 0; // active PWM/I2S audio rate in Hz (-1 = idle); kept
						  // at file scope so the wrap and I2S divider can be
						  // re-derived after a runtime CPU clock change.
static void apply_audio_rate(int rate)
{
#ifdef PICOMITEPICOCALC
	AudioTwice = AUDIO_PWM && rate <= 48000; // (Audio.h; above that the PWM would have fewer steps than a sample's 4096)
	if (AudioTwice)
		rate *= 2;
#endif
	AUDIO_WRAP = (Option.CPU_Speed * 1000) / rate - 1;
	pwm_set_wrap(AUDIO_SLICE, AUDIO_WRAP);
	if (AUDIO_PWM)
	{
		pwm_set_both_levels(AUDIO_SLICE, (int)(((AUDIO_WRAP >> 1) * 4000) / 4096), (int)(((AUDIO_WRAP >> 1) * 4000) / 4096));
	}
	pwm_clear_irq(AUDIO_SLICE);
	if (Option.audio_i2s_bclk)
	{
		float clockdiv = (Option.CPU_Speed * 1000.0f) / (float)(rate * 128);
		pio_sm_set_clkdiv(pioi2s, i2ssm, clockdiv);
	}
}
void setrate(int rate)
{
	if (rate == AudioCurrentRate)
		return;
	if (rate == -1)
	{
		AudioCurrentRate = rate;
		return;
	}
	AudioCurrentRate = rate;
	apply_audio_rate(rate);
}
// Re-derive the PWM wrap and I2S clock divider for the active audio rate after
// the CPU clock changes - both scale with Option.CPU_Speed, so without this the
// 44.1 kHz PWM sample interrupt would tick at the wrong rate and shift the audio
// pitch. No-op when audio is idle. Bypasses setrate()'s same-rate short-circuit,
// which would otherwise refuse to re-apply the unchanged rate.
void ResetAudioRate(void)
{
	if (AudioCurrentRate > 0)
		apply_audio_rate(AudioCurrentRate);
}
#if !defined(NOVS1053)
void playvs1053(int mode)
{
	XCS = PinDef[Option.AUDIO_CS_PIN].GPno;
	XDCS = PinDef[Option.AUDIO_DCS_PIN].GPno;
	DREQ = PinDef[Option.AUDIO_DREQ_PIN].GPno;
	XRST = PinDef[Option.AUDIO_RESET_PIN].GPno;
	VS1053(XCS, XDCS, DREQ, XRST);
	switchToMp3Mode();
	loadDefaultVs1053Patches();
	setVolumes(vol_left, vol_right);
	// playing a file
	setrate(6000); // 32KHz should be fast enough
	if (mode == P_MOD)
	{
		memcpy((char *)sbuff1, wavheader, sizeof(wavheader));
		bcount[1] = 44;
		wav_filesize = bcount[1];
	}
	else
	{
		sbuff1 = GetMemory(WAV_BUFFER_SIZE);
		sbuff2 = GetMemory(WAV_BUFFER_SIZE);
		bcount[1] = onRead(NULL, sbuff1, WAV_BUFFER_SIZE);
		wav_filesize = bcount[1];
	}
	CurrentlyPlaying = mode;
	swingbuf = 1;
	nextbuf = 2;
	ppos = 0;
	playreadcomplete = 0;
	pwm_set_irq0_enabled(AUDIO_SLICE, true);
	pwm_set_enabled(AUDIO_SLICE, true);
	uint64_t t = time_us_64();
	uSec(25);
	while (1)
	{ // read all the headers without stalling
		checkWAVinput();
		uSec(25);
		if (time_us_64() - t > 500000)
			break;
	}
}
void playimmediatevs1053(int play)
{
	if (CurrentlyPlaying == P_WAVOPEN)
		return;
	XCS = PinDef[Option.AUDIO_CS_PIN].GPno;
	XDCS = PinDef[Option.AUDIO_DCS_PIN].GPno;
	DREQ = PinDef[Option.AUDIO_DREQ_PIN].GPno;
	XRST = PinDef[Option.AUDIO_RESET_PIN].GPno;
	VS1053(XCS, XDCS, DREQ, XRST);
	switchToMp3Mode();
	loadDefaultVs1053Patches();
	setVolumes(vol_left, vol_right);
	// playing a file
	setrate(PWM_FREQ); // 16KHz should be fast enough
	CurrentlyPlaying = play;
	playChunk((uint8_t *)toneheader, sizeof(toneheader));
}
#else
void playvs1053(int mode)
{
	(void)mode;
	error("VS1053 audio not enabled");
}
void playimmediatevs1053(int play)
{
	(void)play;
	error("VS1053 audio not enabled");
}
#endif
/* A WAV or FLAC file PLAY cannot play: its decoder freed and its file closed before the error, which left both
   (reported by Gerad, 7.00.00 review C5 and C6, and found in reviewing them) */
static void audio_refuse(bool flac, const char *msg, int n)
{
	if (flac)
	{ // (only the decoder just opened: the other's pointer may be left from an earlier play)
		if (myflac)
			drflac_close(myflac);
		myflac = NULL;
	}
	else
		FreeMemorySafe((void **)&mywav);
	if (WAV_fnbr)
		FileClose(WAV_fnbr);
	WAV_fnbr = 0;
	error((char *)msg, n);
}
void wavcallback(char *p)
{
	int actualrate;
	audiorepeat = 1;
	AppendDefaultExtension((char *)p, ".wav");
	if (CurrentlyPlaying == P_WAV)
	{
		CloseAudio(0);
	}
	WAV_fnbr = FindFreeFileNbr();
	if (!BasicFileOpen(p, WAV_fnbr, FA_READ))
		return;
	strcpy(WAVfilename, p);
	if (AUDIO_USES_VS1053)
	{
		playvs1053(P_WAV);
		return;
	}
	drwav_allocation_callbacks allocationCallbacks;
	allocationCallbacks.pUserData = NULL;
	allocationCallbacks.onMalloc = my_malloc;
	allocationCallbacks.onRealloc = NULL;
	allocationCallbacks.onFree = my_free;
	mywav = GetMemory(sizeof(drwav));
	/* drwav_init's result was not checked: for a file it refuses the rate stayed 0, and the PWM loop below,
	   actualrate += 0, never ended (Ctrl-C included). And the buffers hold mono or stereo: 2048 frames of a
	   5.1 file were 24 KB into 8 KB. */
	if (!drwav_init(mywav, (drwav_read_proc)onRead, (drwav_seek_proc)onSeek, NULL, &allocationCallbacks) ||
	    mywav->sampleRate == 0 || mywav->channels == 0 || mywav->channels > 2)
		audio_refuse(false, "Not a mono or stereo WAV file", 0);
	if (mywav->sampleRate > 44100 * ((int)(Option.CPU_Speed / 126000)))
		audio_refuse(false, "Max %KHz sample rate", 44100 * ((int)(Option.CPU_Speed / 126000)));
	//        PInt(mywav.channels);MMPrintString(" Channels\r\n");
	//        PInt(mywav.bitsPerSample);MMPrintString(" Bits per sample\r\n");
	//        PInt(mywav.sampleRate);MMPrintString(" Sample rate\r\n");
	if (AUDIO_PWM)
	{
		actualrate = mywav->sampleRate;
		while (actualrate < 32000)
		{
			actualrate += mywav->sampleRate;
			audiorepeat++;
		}
		setrate(actualrate);
	}
	else
	{
		setrate(mywav->sampleRate);
	}
	FreeMemorySafe((void **)&sbuff1);
	FreeMemorySafe((void **)&sbuff2);
	sbuff1 = GetMemory(WAV_BUFFER_SIZE);
	sbuff2 = GetMemory(WAV_BUFFER_SIZE);
	ubuff1 = (uint16_t *)sbuff1;
	ubuff2 = (uint16_t *)sbuff2;
	mono = (mywav->channels == 1 ? 1 : 0);
	g_buff1 = (int16_t *)sbuff1;
	g_buff2 = (int16_t *)sbuff2;
	bcount[1] = (volatile unsigned int)drwav_read_pcm_frames_s16(mywav, WAV_BUFFER_SIZE / 4, (drwav_int16 *)sbuff1) * mywav->channels;
	if (AUDIO_SIGNED16)
		i2sconvert((drwav_int16 *)sbuff1, (drwav_int16 *)sbuff1, bcount[1]);
	else
		iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
	wav_filesize = bcount[1];
	CurrentlyPlaying = P_WAV;
	swingbuf = 1;
	nextbuf = 2;
	ppos = 0;
	playreadcomplete = 0;
	pwm_set_irq0_enabled(AUDIO_SLICE, true);
	pwm_set_enabled(AUDIO_SLICE, true);
}

#ifdef USBKEYBOARD
// Play a WAV file embedded as a byte array in flash (e.g. from a C header).
// Safe to call from main-loop context (not from hard interrupt).
void PlayMemWav(const unsigned char *data, unsigned int len)
{
	if (!AUDIO_CONFIGURED)
		return;
	if (CurrentlyPlaying != P_NOTHING)
		return;
	drwav_allocation_callbacks allocationCallbacks = {NULL, my_malloc, NULL, my_free};
	mywav = GetMemory(sizeof(drwav));
	WAV_fnbr = 0; // no file: at the end audio_checks must not close the last WAV file's number (now maybe the user's)
	if (!drwav_init_memory(mywav, data, len, &allocationCallbacks) || mywav->sampleRate == 0 ||
	    mywav->channels == 0 || mywav->channels > 2) // (the buffers hold mono or stereo: C5)
	{
		FreeMemorySafe((void **)&mywav);
		return;
	}
	audiorepeat = 1;
	int actualrate = mywav->sampleRate;
	if (AUDIO_PWM)
	{
		while (actualrate < 32000)
		{
			actualrate += mywav->sampleRate;
			audiorepeat++;
		}
	}
	setrate(actualrate);
	FreeMemorySafe((void **)&sbuff1);
	FreeMemorySafe((void **)&sbuff2);
	sbuff1 = GetMemory(WAV_BUFFER_SIZE);
	sbuff2 = GetMemory(WAV_BUFFER_SIZE);
	ubuff1 = (uint16_t *)sbuff1;
	ubuff2 = (uint16_t *)sbuff2;
	mono = (mywav->channels == 1 ? 1 : 0);
	g_buff1 = (int16_t *)sbuff1;
	g_buff2 = (int16_t *)sbuff2;
	bcount[1] = (volatile unsigned int)drwav_read_pcm_frames_s16(mywav, WAV_BUFFER_SIZE / 4, (drwav_int16 *)sbuff1) * mywav->channels;
	if (AUDIO_SIGNED16)
		i2sconvert((drwav_int16 *)sbuff1, (drwav_int16 *)sbuff1, bcount[1]);
	else
		iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
	wav_filesize = bcount[1];
	CurrentlyPlaying = P_WAV;
	swingbuf = 1;
	nextbuf = 2;
	ppos = 0;
	playreadcomplete = 0;
	pwm_set_irq0_enabled(AUDIO_SLICE, true);
	pwm_set_enabled(AUDIO_SLICE, true);
}
#endif /* USBKEYBOARD */

void mp3callback(char *p, int position)
{
	audiorepeat = 1;
	AppendDefaultExtension((char *)p, ".mp3");
	if (CurrentlyPlaying == P_MP3)
	{
		CloseAudio(0);
	}
	WAV_fnbr = FindFreeFileNbr();
	strcpy(WAVfilename, p);
	if (!BasicFileOpen(p, WAV_fnbr, FA_READ))
		return;
	if (AUDIO_USES_VS1053)
	{
		positionfile(WAV_fnbr, position, true);
		playvs1053(P_MP3);
		return;
	}
#ifdef rp2350
	int actualrate;
	drmp3_allocation_callbacks allocationCallbacks;
	allocationCallbacks.pUserData = NULL;
	allocationCallbacks.onMalloc = my_malloc;
	allocationCallbacks.onRealloc = my_realloc;
	allocationCallbacks.onFree = my_free;
	if (CurrentlyPlaying == P_MP3)
	{
		CloseAudio(0);
	}
	mymp3 = GetMemory(sizeof(drmp3));
	if (drmp3_init(mymp3, (drmp3_read_proc)onRead, (drmp3_seek_proc)onSeek, NULL, &allocationCallbacks) == DRMP3_FALSE)
		error("Mp3 init");
	FreeMemorySafe((void *)&sbuff1);
	FreeMemorySafe((void *)&sbuff2);
	//	PInt(mymp3->channels);MMPrintString(" Channels\r\n");
	//	PInt(mymp3->sampleRate);MMPrintString(" Sample rate\r\n");
	sbuff1 = GetMemory(MP3_BUFFER_SIZE);
	sbuff2 = GetMemory(MP3_BUFFER_SIZE);
	ubuff1 = (uint16_t *)sbuff1;
	ubuff2 = (uint16_t *)sbuff2;
	g_buff1 = (int16_t *)sbuff1;
	g_buff2 = (int16_t *)sbuff2;
	mono = (mymp3->channels == 1 ? 1 : 0);
	if (AUDIO_PWM)
	{
		actualrate = mymp3->sampleRate;
		while (actualrate < PWM_FREQ)
		{
			actualrate += mymp3->sampleRate;
			audiorepeat++;
		}
		setrate(actualrate);
	}
	else
	{
		setrate(mymp3->sampleRate);
	}
	bcount[1] = drmp3_read_pcm_frames_s16(mymp3, MP3_BUFFER_SIZE / 4, (drmp3_int16 *)sbuff1) * mymp3->channels;
	if (!AUDIO_SIGNED16)
		iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
	else
		i2sconvert(g_buff1, (int16_t *)sbuff1, bcount[1]);
	wav_filesize = bcount[1];
	CurrentlyPlaying = P_MP3;
	swingbuf = 1;
	nextbuf = 2;
	ppos = 0;
	playreadcomplete = 0;
	pwm_set_irq0_enabled(AUDIO_SLICE, true);
	pwm_set_enabled(AUDIO_SLICE, true);
//	MMPrintString("Playing ");MMPrintString(p);PRet();
#endif
}
void midicallback(char *p)
{
	AppendDefaultExtension((char *)p, ".mid");
	if (CurrentlyPlaying == P_MIDI)
	{
		CloseAudio(0);
	}
	WAV_fnbr = FindFreeFileNbr();
	if (!BasicFileOpen(p, WAV_fnbr, FA_READ))
		return;
	strcpy(WAVfilename, p);
	playvs1053(P_MIDI);
}
void flaccallback(char *p)
{
	int actualrate;
	audiorepeat = 1;
	AppendDefaultExtension((char *)p, ".flac");
	if (CurrentlyPlaying == P_FLAC)
	{
		CloseAudio(0);
	}
	WAV_fnbr = FindFreeFileNbr();
	if (!BasicFileOpen(p, WAV_fnbr, FA_READ))
		return;
	strcpy(WAVfilename, p);
	if (AUDIO_USES_VS1053)
	{
		playvs1053(P_FLAC);
		return;
	}
	drflac_allocation_callbacks allocationCallbacks;
	allocationCallbacks.pUserData = NULL;
	allocationCallbacks.onMalloc = my_malloc;
	allocationCallbacks.onRealloc = NULL;
	allocationCallbacks.onFree = my_free;
	myflac = drflac_open((drflac_read_proc)onRead, (drflac_seek_proc)onSeek, NULL, &allocationCallbacks);
	/* NULL for a file dr_flac refuses (it was read at once), and the buffers hold mono or stereo (C5, C6) */
	if (myflac == NULL || myflac->sampleRate == 0 || myflac->channels == 0 || myflac->channels > 2)
		audio_refuse(true, "Not a mono or stereo FLAC file", 0);
#ifdef rp2350
	if (myflac->sampleRate > 48000 * ((int)((float)Option.CPU_Speed / 126000.0f)))
		audio_refuse(true, "Max %KHz sample rate", 48000 * ((int)((float)Option.CPU_Speed / 126000.0f)));
#else
	if (myflac->sampleRate > 44100 * ((int)((float)Option.CPU_Speed / 126000.0f)))
		audio_refuse(true, "Max %KHz sample rate", 44100 * ((int)((float)Option.CPU_Speed / 126000.0f)));
#endif
	//	PInt(myflac->channels);MMPrintString(" Channels\r\n");
	//	PInt(myflac->bitsPerSample);MMPrintString(" Bits per sample\r\n");
	//	PInt(myflac->sampleRate);MMPrintString(" Sample rate\r\n");
	mono = (myflac->channels == 1 ? 1 : 0);
	if (AUDIO_PWM)
	{
		actualrate = myflac->sampleRate;
		while (actualrate < PWM_FREQ)
		{
			actualrate += myflac->sampleRate;
			audiorepeat++;
		}
		setrate(actualrate);
	}
	else
	{
		setrate(myflac->sampleRate);
	}
	FreeMemorySafe((void **)&sbuff1);
	FreeMemorySafe((void **)&sbuff2);
	sbuff1 = GetMemory(FLAC_BUFFER_SIZE);
	sbuff2 = GetMemory(FLAC_BUFFER_SIZE);
	ubuff1 = (uint16_t *)sbuff1;
	ubuff2 = (uint16_t *)sbuff2;
	g_buff1 = (int16_t *)sbuff1;
	g_buff2 = (int16_t *)sbuff2;
	if (AUDIO_SIGNED16)
	{
		bcount[1] = (volatile unsigned int)drflac_read_pcm_frames_s16(myflac, FLAC_BUFFER_SIZE / 4, (drwav_int16 *)sbuff1) * myflac->channels;
		i2sconvert((drwav_int16 *)sbuff1, (drwav_int16 *)sbuff1, bcount[1]);
	}
	else
	{
		bcount[1] = (volatile unsigned int)drflac_read_pcm_frames_s16(myflac, FLAC_BUFFER_SIZE / 4, (drwav_int16 *)sbuff1) * myflac->channels;
		iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
	}
	wav_filesize = bcount[1];
	CurrentlyPlaying = P_FLAC;
	swingbuf = 1;
	nextbuf = 2;
	ppos = 0;
	playreadcomplete = 0;
	pwm_set_irq0_enabled(AUDIO_SLICE, true);
	pwm_set_enabled(AUDIO_SLICE, true);
}
void modcallback(char *p)
{
	int fsize;
	AppendDefaultExtension(p, ".MOD");
	if (CurrentlyPlaying == P_MOD)
		CloseAudio(0);
	if (CurrentlyPlaying != P_NOTHING)
		return;
#ifdef rp2350
	if (!(modbuff || PSRAMsize))
		return;
#else
	if (!modbuff)
		return;
#endif
	fsize = FileSize(p);
	if (fsize <= 0)
		return;
	WAV_fnbr = FindFreeFileNbr();
	if (!BasicFileOpen(p, WAV_fnbr, FA_READ))
		return;
	strcpy(WAVfilename, p);
	modfilesamplerate = 22050;
	WAVInterrupt = NULL;
	WAVcomplete = 0;
	noloop = 0;
	sbuff1 = GetMemory(MOD_BUFFER_SIZE);
	sbuff2 = GetMemory(MOD_BUFFER_SIZE);
	ubuff1 = (uint16_t *)sbuff1;
	ubuff2 = (uint16_t *)sbuff2;
	g_buff1 = (int16_t *)sbuff1;
	g_buff2 = (int16_t *)sbuff2;
	int alreadythere = 1;
#ifdef rp2350
	if (!PSRAMsize)
	{
#endif
		if (RoundUpK4(fsize) > ModBuffSize)
		{
			FileClose(WAV_fnbr);
			FreeMemorySafe((void **)&sbuff1);
			FreeMemorySafe((void **)&sbuff2);
			return;
		}
		char *check = modbuff;
		while (!FileEOF(WAV_fnbr))
		{
			if (*check++ != FileGetChar(WAV_fnbr))
			{
				alreadythere = 0;
				break;
			}
		}
#ifdef rp2350
	}
	else
	{
		modbuff = GetMemory(RoundUpK4(fsize));
		positionfile(WAV_fnbr, 0, false);
		char *r = modbuff;
		while (!FileEOF(WAV_fnbr))
			*r++ = FileGetChar(WAV_fnbr);
	}
#endif
	if (!alreadythere)
	{
		unsigned char *r = GetTempStrMemory();
		positionfile(WAV_fnbr, 0, false);
		uint32_t j = ModBuffStart;
		disable_interrupts_pico();
		safe_flash_range_erase(j, RoundUpK4(fsize));
		enable_interrupts_pico();
		while (!FileEOF(WAV_fnbr))
		{
			memset(r, 0, 256);
			for (int i = 0; i < 256; i++)
			{
				if (FileEOF(WAV_fnbr))
					break;
				r[i] = FileGetChar(WAV_fnbr);
			}
			disable_interrupts_pico();
			safe_flash_range_program(j, (uint8_t *)r, 256);
			enable_interrupts_pico();
			routinechecks();
			j += 256;
		}
		FileClose(WAV_fnbr);
	}
	FileClose(WAV_fnbr);
	mcontext = GetMemory(sizeof(modcontext));
	hxcmod_init(mcontext);
	hxcmod_setcfg(mcontext, modfilesamplerate, 1, 1);
	hxcmod_load(mcontext, (void *)modbuff, fsize);
	if (!mcontext->mod_loaded)
	{
		FreeMemorySafe((void **)&mcontext);
		FreeMemorySafe((void **)&sbuff1);
		FreeMemorySafe((void **)&sbuff2);
		return;
	}
	if (AUDIO_USES_VS1053)
	{
		playvs1053(P_MOD);
		return;
	}
	hxcmod_fillbuffer(mcontext, (msample *)sbuff1, MOD_BUFFER_SIZE / 8, NULL, noloop);
	wav_filesize = MOD_BUFFER_SIZE / 4;
	bcount[1] = MOD_BUFFER_SIZE / 4;
	bcount[2] = 0;
	if (AUDIO_SIGNED16)
		i2sconvert(g_buff1, (int16_t *)sbuff1, bcount[1]);
	else
		iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
	nchannels = 2;
	CurrentlyPlaying = P_MOD;
	swingbuf = 1;
	nextbuf = 2;
	ppos = 0;
	playreadcomplete = 0;
	setrate(44100);
	audiorepeat = 2;
	pwm_set_irq0_enabled(AUDIO_SLICE, true);
	pwm_set_enabled(AUDIO_SLICE, true);
}
void rampvolume(int l, int r, int channel, int target)
{
	if (l)
		sound_v_target_left[channel] = target;
	if (r)
		sound_v_target_right[channel] = target;
}

void setnoise(void)
{
	uint32_t noise;
	int i;
	if (noisetable)
		return;
	noisetable = GetMemory(4096 * sizeof(uint16_t));
	for (i = 0; i < 4096; i++)
	{
		noise = rand() % 3800 + 100;
		noisetable[i] = (int)noise;
	}
	return;
}
unsigned int readarray(char *sbuff)
{
	short *buff = (short *)sbuff;
	int count = arraysize - arraypos;
	if (count > WAV_BUFFER_SIZE / (sizeof(short) * 2))
		count = WAV_BUFFER_SIZE / ((sizeof(short)) * 2);
	for (int i = arraypos; i < arraypos + count; i++)
	{
		*buff++ = leftarray[i];
		*buff++ = rightarray[i];
	}
	arraypos += count;
	if (count < WAV_BUFFER_SIZE / (sizeof(short) * 2))
		playreadcomplete = 1;
	return count * 2;
};

#ifdef rp2350
// Advance the ADSR envelope for one channel by one sample tick (16.16 fixed-point)
// ch: 0=left, 1=right
static inline void adsr_tick(int ch)
{
	switch (adsr_phase[ch])
	{
	case ADSR_ATTACK:
		adsr_level[ch] += adsr_attack_inc[ch];
		if (adsr_level[ch] >= (2000 << 16))
		{
			adsr_level[ch] = (2000 << 16);
			adsr_phase[ch] = ADSR_DECAY;
		}
		break;
	case ADSR_DECAY:
		adsr_level[ch] -= adsr_decay_dec[ch];
		if (adsr_level[ch] <= adsr_sustain_level[ch])
		{
			adsr_level[ch] = adsr_sustain_level[ch];
			adsr_phase[ch] = (adsr_sustain_level[ch] > 0) ? ADSR_SUSTAIN : ADSR_IDLE;
		}
		break;
	case ADSR_SUSTAIN:
		// hold at sustain level - nothing to do
		break;
	case ADSR_RELEASE:
		adsr_level[ch] -= adsr_release_dec[ch];
		if (adsr_level[ch] <= 0)
		{
			adsr_level[ch] = 0;
			adsr_phase[ch] = ADSR_IDLE;
		}
		break;
	default:
		break;
	}
}

// Fill a buffer with looping sample data, applying independent ADSR envelopes
// and phase accumulators per channel (left=0, right=1).
// Uses 16.16 fixed-point phase accumulators to step through waveform tables
// at the correct rate for each channel's desired pitch.
unsigned int readsamplearray(char *sbuff)
{
	short *buff = (short *)sbuff;
	int maxcount = WAV_BUFFER_SIZE / (sizeof(short) * 2);
	uint32_t cycle_wrap = (uint32_t)sample_cycle_len << 16;
	int actual = 0;
	for (int i = 0; i < maxcount; i++)
	{
		int idx_l = (sample_phase[0] >> 16) % sample_cycle_len;
		int idx_r = (sample_phase[1] >> 16) % sample_cycle_len;
		int env_l = adsr_level[0] >> 16; // extract integer part (0-2000)
		int env_r = adsr_level[1] >> 16;
		// Read low 16 bits of each int64 element (idx*4 skips sign-extension shorts)
		*buff++ = (short)((int)leftarray[idx_l * 4] * env_l / 2000);
		*buff++ = (short)((int)rightarray[idx_r * 4] * env_r / 2000);
		actual++;
		sample_phase[0] += sample_phase_inc[0];
		if (sample_phase[0] >= cycle_wrap)
			sample_phase[0] -= cycle_wrap;
		sample_phase[1] += sample_phase_inc[1];
		if (sample_phase[1] >= cycle_wrap)
			sample_phase[1] -= cycle_wrap;
		adsr_tick(0);
		adsr_tick(1);
		if (adsr_phase[0] == ADSR_IDLE && adsr_level[0] <= 0 &&
			adsr_phase[1] == ADSR_IDLE && adsr_level[1] <= 0)
		{
			// Zero-fill the rest of the buffer to avoid pops/ticks
			for (int j = actual; j < maxcount; j++)
			{
				*buff++ = 0;
				*buff++ = 0;
			}
			playreadcomplete = 1; // both envelopes finished
			break;
		}
	}
	return actual * 2;
}
#endif
/*  @endcond */
// The MMBasic command:  PLAY
/* Start track n of the album - the files of a directory given to PLAY WAV,
   FLAC, MP3 or MIDI, or the file manager's marked files - with the decoder
   its extension needs, so one list may mix the four formats.  Sets
   trackplaying; returns 0 when there is no such track or no decoder for it. */
int PlayAlbumTrack(int n)
{
	char *fn, *ext;
	if (alist == NULL || n < 0 || n > trackstoplay)
		return 0;
	trackplaying = n;
	fn = alist[n].fn;
	ext = strrchr(fn, '.');
	if (ext == NULL)
		return 0;
	if (strcasecmp(ext, ".wav") == 0)
		wavcallback(fn);
	else if (strcasecmp(ext, ".flac") == 0)
		flaccallback(fn);
	else if (strcasecmp(ext, ".mp3") == 0)
		mp3callback(fn, 0);
	else if (strcasecmp(ext, ".mid") == 0 || strcasecmp(ext, ".midi") == 0)
		midicallback(fn);
	else
		return 0;
	return 1;
}

// a bare option letter (PLAY SOUND 1, L, S, 440) is the whole argument: checkstring() alone takes s$ or l(1)
// for the letter, whatever they hold (issue #112)
static int OptionLetter(unsigned char *p, const char *letter)
{
	unsigned char *tp = checkstring(p, (unsigned char *)letter);
	return tp != NULL && *tp == 0;
}

// PLAY MODSAMPLE, as the CMM2's (76c2869, and the pan):
//   PLAY MODSAMPLE sampleno, channel [, volume] [, samplerate] [, pan] [, LOOP]   a sample of the MOD file over it
//   PLAY MODSAMPLE CHANGE channel [, volume] [, samplerate] [, pan]   a playing one's volume, rate or pan, where it is
//   PLAY MODSAMPLE STOP [channel]                                     one channel stopped, or all four
// LOOP may end the list after any argument from the channel on. The rate is the MOD player's period, 3579545 / rate.
// pan is -100 (the left speaker only) to 100 (the right only), 0 (both, the default) between: a simple balance.
static void MIPS16 __attribute__((noinline)) ModSampleCommand(unsigned char *tp)
{
	unsigned char *q;
	if ((q = checkstring(tp, (unsigned char *)"STOP")))
	{
		int ch = -1;
		if (*q)
			ch = getint(q, 1, NUMMAXSEFFECTS) - 1;
		if (CurrentlyPlaying == P_MOD || CurrentlyPlaying == P_PAUSE_MOD)
			hxcmod_stopsoundeffect(mcontext, ch);
		return; // (no MOD file: nothing is playing, and no error)
	}
	if ((q = checkstring(tp, (unsigned char *)"CHANGE")))
	{
		getcsargs(&q, 7);
		if (!(argc == 1 || argc == 3 || argc == 5 || argc == 7))
			StandardError(2);
		if (!(CurrentlyPlaying == P_MOD || CurrentlyPlaying == P_PAUSE_MOD))
			error("Samples play over MOD file");
		int ch = getint(argv[0], 1, NUMMAXSEFFECTS) - 1, volume = -1;
		unsigned int period = 0;
		if (argc >= 3 && *argv[2])
		{
			int vol = getint(argv[2], 0, 64);
			volume = vol ? vol - 1 : 0; // (as the start's: 1 to 64 is 0 to 63)
		}
		if (argc >= 5 && *argv[4])
			period = 3579545 / getint(argv[4], 150, 500000);
		int pan = HXCMOD_PAN_KEEP;
		if (argc == 7 && *argv[6])
			pan = getint(argv[6], -100, 100);
		hxcmod_changesoundeffect(mcontext, ch, volume, period, pan); // (a channel that has ended: no matter)
		return;
	}
	unsigned short sampnum, seffectnum;
	unsigned char volume;
	unsigned int samprate;
	int loop = 0, pan = 0;
	getcsargs(&tp, 11);
	if (!(argc == 3 || argc == 5 || argc == 7 || argc == 9 || argc == 11))
		StandardError(2);
	if (argc >= 5 && OptionLetter(argv[argc - 1], "LOOP"))
	{
		loop = 1;
		argc -= 2;
	}
	if (argc > 9)
		StandardError(2);

	if (!(CurrentlyPlaying == P_MOD))
		error("Samples play over MOD file");

	sampnum = getint(argv[0], 1, 31) - 1; // (a MOD file's 31 samples: 32 read past the player's tables)

	seffectnum = getint(argv[2], 1, NUMMAXSEFFECTS) - 1;

	volume = 63;
	if (argc >= 5 && *argv[4])
	{
		int vol = getint(argv[4], 0, 64);
		volume = vol ? vol - 1 : 0; // 0 to 63 for hxcmod; volume is unsigned, so not 0 - 1
	}
	samprate = 16000;
	if (argc >= 7 && *argv[6])
		samprate = getint(argv[6], 150, 500000);
	if (argc == 9 && *argv[8])
		pan = getint(argv[8], -100, 100);

	hxcmod_playsoundeffect(mcontext, sampnum, seffectnum, volume, 3579545 / samprate, loop, pan);
}

// PLAY SOUND's position or type: which of letters the argument is, written alone (L) or as a string's value ("L", a$), or
// 0. A string is worked out here, once: it was for each letter, and each side, it was tried for.
static int MIPS16 SoundLetter(unsigned char *arg, const char *letters)
{
	const char *l;
	char s[2] = {0, 0}, *p;
	for (l = letters; *l; l++)
	{
		s[0] = *l;
		if (*l != 'M' && OptionLetter(arg, s)) // (M, the old name for both sides, is taken as a string only)
			return *l;
	}
	p = (char *)getCstring(arg);
	return *p && p[1] == 0 && strchr(letters, mytoupper(*p)) ? mytoupper(*p) : 0;
}
static uint16_t *MIPS16 SoundType(int c)
{
	switch (c)
	{
	case 'O':
		return (uint16_t *)nulltable;
	case 'Q':
		return (uint16_t *)squaretable;
	case 'T':
		return (uint16_t *)triangletable;
	case 'W':
		return (uint16_t *)sawtable;
	case 'S':
		return (uint16_t *)SineTable;
	case 'P':
		setnoise();
		return (uint16_t *)noisetable;
	case 'N':
		return (uint16_t *)whitenoise;
	case 'U':
		return (uint16_t *)usertable;
	}
	error("Invalid type");
	return NULL;
}
/* A PLAY command's arguments are all worked out before anything of the sound's is looked at or set: a FUNCTION in one of
   them can play or stop a sound itself, and an error in a late one leaves a sound that is playing as it was. */
static void PlayArrays(unsigned char **argv, int size) // PLAY ARRAY's and SAMPLE's two, of size values of 16 bits each
{
	int64_t *l, *r;
	int nl = parseintegerarray(argv[0], &l, 1, 1, NULL, false, NULL), nr = parseintegerarray(argv[2], &r, 2, 1, NULL, false, NULL);
	RequireGlobal(l); // read while it plays
	RequireGlobal(r);
	if (nl != nr || nl * 4 != size)
		StandardError(16);
	leftarray = (short *)l;
	rightarray = (short *)r;
}
static char *PlayInt(unsigned char *arg) // the interrupt routine it names
{
	if (!CurrentLinePtr)
		error("No program running");
	return (char *)GetIntAddress(arg);
}
static void PlaySetInt(char *routine) // (NULL: a finished earlier sound's must not run when this one ends)
{
	WAVInterrupt = NULL;
	WAVcomplete = false;
	WAVInterrupt = routine;
	if (routine)
		IntSignal();
}
static void PlayInUse(void) { error("Sound output in use for $", PlayingStr[CurrentlyPlaying]); }
static void PlayFree(void) // nothing may be playing
{
	if (CurrentlyPlaying == P_WAVOPEN)
		CloseAudio(1);
	if (CurrentlyPlaying != P_NOTHING)
		PlayInUse();
}
bool MIPS16 AudioKeeps(void) // (Kept, MMBasic.c)
{
	if (usertable != NULL && Kept(usertable))
		return true; // (until PLAY CLOSE)
	if (streambuffer != NULL && (Kept(streambuffer) || Kept(streamwritepointer) || Kept(streamreadpointer)))
		return true;
	if (CurrentlyPlaying == P_ARRAY || CurrentlyPlaying == P_PAUSE_ARRAY
#ifdef rp2350
		|| CurrentlyPlaying == P_SAMPLE || CurrentlyPlaying == P_PAUSE_SAMPLE
#endif
	)
		return Kept(leftarray) || Kept(rightarray);
	return false;
}
void MIPS16 cmd_play(void)
{
	unsigned char *tp;
	if (checkstring(cmdline, (unsigned char *)"STOP"))
	{
		if (CurrentlyPlaying == P_NOTHING)
			return;
		CloseAudio(1);
		return;
	}
	if (!AUDIO_CONFIGURED)
		error((char *)"Audio not enabled");
	if ((tp = checkstring(cmdline, (unsigned char *)"LOAD SOUND")))
	{
		if (AUDIO_USES_VS1053)
			error("Not available with VS1053 audio");
		if (usertable != NULL)
			error("Already loaded");
		//        unsigned int nbr;
		uint16_t *dd;
		int64_t *aint;
		skipspace(tp);
		int size = parseintegerarray(tp, &aint, 1, 1, NULL, false, NULL);
		RequireGlobal(aint); // read by PLAY SOUND while it plays
		dd = (uint16_t *)aint;
		if (size != 1024)
			StandardError(17);
		usertable = dd;
		return;
	}
#ifdef LOADER
	if ((tp = checkstring(cmdline, (unsigned char *)"TTS")))
	{
		cmd_tts(tp);
		return;
	}
#endif
	if (checkstring(cmdline, (unsigned char *)"NEXT"))
	{
		if (CurrentlyPlaying == P_FLAC || CurrentlyPlaying == P_WAV || CurrentlyPlaying == P_MP3 || CurrentlyPlaying == P_MIDI)
		{
			if (trackplaying == trackstoplay)
			{
				if (!CurrentLinePtr)
					MMPrintString("Last track is playing\r\n");
				return;
			}
			PlayAlbumTrack(trackplaying + 1);
		}
		else
			error("Nothing to play");

		return;
	}
	if (checkstring(cmdline, (unsigned char *)"PREVIOUS"))
	{
		if (CurrentlyPlaying == P_FLAC || CurrentlyPlaying == P_WAV || CurrentlyPlaying == P_MP3 || CurrentlyPlaying == P_MIDI)
		{
			if (trackplaying == 0)
			{
				if (!CurrentLinePtr)
					MMPrintString("First track is playing\r\n");
				return;
			}
			PlayAlbumTrack(trackplaying - 1);
		}
		else
			error("Nothing to play");

		return;
	}
	if (checkstring(cmdline, (unsigned char *)"PAUSE"))
	{
		if (CurrentlyPlaying < P_STOP)
			return; // already paused
		if (CurrentlyPlaying == P_TONE)
			CurrentlyPlaying = P_PAUSE_TONE;
		else if (CurrentlyPlaying == P_SOUND)
			CurrentlyPlaying = P_PAUSE_SOUND;
		else if (CurrentlyPlaying == P_WAV)
			CurrentlyPlaying = P_PAUSE_WAV;
		else if (CurrentlyPlaying == P_FLAC)
			CurrentlyPlaying = P_PAUSE_FLAC;
		else if (CurrentlyPlaying == P_MP3)
			CurrentlyPlaying = P_PAUSE_MP3;
		else if (CurrentlyPlaying == P_MOD)
			CurrentlyPlaying = P_PAUSE_MOD;
		else if (CurrentlyPlaying == P_ARRAY)
			CurrentlyPlaying = P_PAUSE_ARRAY;
#ifdef rp2350
		else if (CurrentlyPlaying == P_SAMPLE)
			CurrentlyPlaying = P_PAUSE_SAMPLE;
#endif
		else if (CurrentlyPlaying == P_BBC)
			CurrentlyPlaying = P_PAUSE_BBC;
#ifdef LOADER
		else if (CurrentlyPlaying == P_TTS)
			CurrentlyPlaying = P_PAUSE_TTS;
#endif
		else
			error("Nothing playing");
		return;
	}
	if (checkstring(cmdline, (unsigned char *)"RESUME"))
	{
		if (CurrentlyPlaying == P_PAUSE_TONE)
			CurrentlyPlaying = P_TONE;
		else if (CurrentlyPlaying == P_PAUSE_SOUND)
			CurrentlyPlaying = P_SOUND;
		else if (CurrentlyPlaying == P_PAUSE_WAV)
			CurrentlyPlaying = P_WAV;
		else if (CurrentlyPlaying == P_PAUSE_FLAC)
			CurrentlyPlaying = P_FLAC;
		else if (CurrentlyPlaying == P_PAUSE_MP3)
			CurrentlyPlaying = P_MP3;
		else if (CurrentlyPlaying == P_PAUSE_MOD)
			CurrentlyPlaying = P_MOD;
		else if (CurrentlyPlaying == P_PAUSE_ARRAY)
			CurrentlyPlaying = P_ARRAY;
#ifdef rp2350
		else if (CurrentlyPlaying == P_PAUSE_SAMPLE)
			CurrentlyPlaying = P_SAMPLE;
#endif
		else if (CurrentlyPlaying == P_PAUSE_BBC)
			CurrentlyPlaying = P_BBC;
#ifdef LOADER
		else if (CurrentlyPlaying == P_PAUSE_TTS)
			CurrentlyPlaying = P_TTS;
#endif
		else
			error("Nothing to resume");
		return;
	}
	if (checkstring(cmdline, (unsigned char *)"CLOSE"))
	{
		CloseAudio(1);
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"VOLUME")))
	{
		getcsargs(&tp, 3);
		if (argc < 1)
			StandardError(2);
		int vl = *argv[0] ? getint(argv[0], 0, 100) : -1, vr = argc == 3 ? getint(argv[2], 0, 100) : -1;
		if (vl >= 0)
			vol_target_left = vl;
		if (vr >= 0)
			vol_target_right = vr;
		if (CurrentlyPlaying == P_TONE && vol_target_left != vol_target_right && mono)
			mono = 0;
		if (AUDIO_USES_VS1053 && CurrentlyPlaying != P_NOTHING)
		{
			vol_left = vol_target_left;
			vol_right = vol_target_right;
			pwm_set_irq0_enabled(AUDIO_SLICE, false);
			setVolumes(vol_left, vol_right);
			pwm_set_irq0_enabled(AUDIO_SLICE, true);
			pwm_set_enabled(AUDIO_SLICE, true);
		}
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"TONE")))
	{
		float f_left, f_right; // SoundPlay is set below, once the arguments have passed: a failed PLAY TONE must not shorten a running tone
		float hw, duration;
		uint64_t PlayDuration = 0xffffffffffffffff; // default is to play forever
													//        uint64_t  x;
		{											// get the command line arguments
			getcsargs(&tp, 7);
			if (!(argc == 3 || argc == 5 || argc == 7))
				StandardError(2);
			//			if(Option.AUDIO_MISO_PIN)error("Not available with VS1053 audio");
			f_left = getnumber(argv[0]); // get the arguments
			f_right = getnumber(argv[2]);
			if (f_left < 0.0 || f_left > 22050.0)
				error("Valid is 0Hz to 20KHz");
			if (f_right < 0.0 || f_right > 22050.0)
				error("Valid is 0Hz to 20KHz");
			if (argc > 4)
			{
				duration = ((float)getint(argv[4], 0, INT_MAX) / 1000.0); // tone duration in seconds
				PlayDuration = (uint64_t)duration;
			}
			else
				duration = 1;
			char *routine = argc == 7 ? PlayInt(argv[6]) : NULL;
			if (!(CurrentlyPlaying == P_NOTHING || CurrentlyPlaying == P_TONE || CurrentlyPlaying == P_PAUSE_TONE || CurrentlyPlaying == P_STOP || CurrentlyPlaying == P_WAVOPEN))
				PlayInUse();
			mono = f_left == f_right && vol_target_left == vol_target_right;
			PlaySetInt(routine);
			if (duration == 0)
				return;
			if (PlayDuration != 0xffffffffffffffff && f_left >= 10.0)
			{
				hw = ((float)PWM_FREQ / (float)f_left); // number of interrupts per cycle
				duration = duration * (float)PWM_FREQ;	// number of interrupts for the requested waveform
														// This should now be an exact multiple of the number per waveform
				PlayDuration = (((uint64_t)(duration / hw)) * hw);
			}
			else if (PlayDuration != 0xffffffffffffffff)
				PlayDuration = duration * (float)PWM_FREQ;
			pwm_set_irq0_enabled(AUDIO_SLICE, false);
			PhaseM_left = f_left / (float)PWM_FREQ * 4096.0;
			PhaseM_right = f_right / (float)PWM_FREQ * 4096.0;
			WAV_fnbr = 0;

			SoundPlay = PlayDuration;
			if (!(CurrentlyPlaying == P_PAUSE_TONE || CurrentlyPlaying == P_TONE))
			{
				audiorepeat = 1; // the samples are made at PWM_FREQ: a WAV or MOD before (or the USB chime) left it at 2-4 (#145)
				setrate(PWM_FREQ);
				PhaseAC_right = 0.0;
				PhaseAC_left = 0.0;
				if (AUDIO_USES_VS1053)
					playimmediatevs1053(P_TONE);
				FreeMemorySafe((void **)&sbuff1);
				FreeMemorySafe((void **)&sbuff2);
				sbuff1 = GetMemory(TONE_BUFFER_SIZE);
				sbuff2 = GetMemory(TONE_BUFFER_SIZE);
				ubuff1 = (uint16_t *)sbuff1;
				ubuff2 = (uint16_t *)sbuff2;
				g_buff1 = (int16_t *)sbuff1;
				g_buff2 = (int16_t *)sbuff2;
				// Prime buffer 1 with tone samples
				bcount[1] = bcount[2] = 0;
				ppos = 0;
				swingbuf = 1;
				nextbuf = 2;
				playreadcomplete = 0;
				if (AUDIO_USES_VS1053)
				{
					bcount[1] = fillToneBuffer(sbuff1, TONE_BUFFER_SIZE) * 2; // bytes for VS1053
				}
				else if (AUDIO_SIGNED16)
				{
					bcount[1] = fillToneBuffer(sbuff1, TONE_BUFFER_SIZE);
					i2sconvert(g_buff1, (int16_t *)sbuff1, bcount[1]);
				}
				else
				{
					bcount[1] = fillToneBuffer(sbuff1, TONE_BUFFER_SIZE);
					iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
				}
				wav_filesize = bcount[1];
				CurrentlyPlaying = P_TONE;
				pwm_set_irq0_enabled(AUDIO_SLICE, true);
				pwm_set_enabled(AUDIO_SLICE, true);
			}
			else
			{
				// Repeat call: clear end-of-stream and re-enable IRQ
				// so fillToneBuffer picks up the new SoundPlay/PhaseM
				playreadcomplete = 0;
				wav_filesize = 1;
				pwm_set_irq0_enabled(AUDIO_SLICE, true);
			}
			return;
		}
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"ARRAY")))
	{ // PLAY ARRAY left%(), right%(), frequency, startpos, endpos, interrupt
		float freq;
		getcsargs(&tp, 11); // this MUST be the first executable line in the function
		if (!(argc == 11 || argc == 9 || argc == 7 || argc == 5))
			StandardError(2);
		int64_t *a;
		int size = parseintegerarray(argv[0], &a, 1, 1, NULL, false, NULL) * 4, start = 0;
		freq = getnumber(argv[4]);
		if (freq < 10.0 || freq > 48000.0)
			error("Invalid frequency 10.0 - 48000.0");
		if (argc >= 7 && *argv[6])
			start = getint(argv[6], 0, size - 1);
		int end = argc >= 9 && *argv[8] ? getint(argv[8], start, size) : size;
		char *routine = argc == 11 ? PlayInt(argv[10]) : NULL;
		if (!(CurrentlyPlaying == P_NOTHING || CurrentlyPlaying == P_STOP || CurrentlyPlaying == P_WAVOPEN || CurrentlyPlaying == P_ARRAY || CurrentlyPlaying == P_PAUSE_ARRAY))
			PlayInUse(); // the buffers below belong to whatever is playing
		PlayArrays(argv, size); // (last: a FUNCTION in the others can ERASE them)
		if (CurrentlyPlaying == P_ARRAY || CurrentlyPlaying == P_PAUSE_ARRAY)
			AudioStopInterrupt(); // (as PLAY SAMPLE: the one heard fades out before its buffers go)
		arraypos = start;
		arraysize = end;
		PlaySetInt(routine);
		audiorepeat = 1;
		float actualrate = freq;
		while (actualrate < 32000)
		{
			actualrate += freq;
			audiorepeat++;
		}
		setrate(actualrate);
		FreeMemorySafe((void **)&sbuff1);
		FreeMemorySafe((void **)&sbuff2);
		sbuff1 = GetMemory(WAV_BUFFER_SIZE);
		sbuff2 = GetMemory(WAV_BUFFER_SIZE);
		ubuff1 = (uint16_t *)sbuff1;
		ubuff2 = (uint16_t *)sbuff2;
		mono = 0;
		g_buff1 = (int16_t *)sbuff1;
		g_buff2 = (int16_t *)sbuff2;
		bcount[2] = 0;
		playreadcomplete = 0;
		bcount[1] = (volatile unsigned int)readarray(sbuff1);
		if (AUDIO_SIGNED16)
			i2sconvert((drwav_int16 *)sbuff1, (drwav_int16 *)sbuff1, bcount[1]);
		else
			iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
		wav_filesize = bcount[1];
		CurrentlyPlaying = P_ARRAY;
		swingbuf = 1;
		nextbuf = 2;
		ppos = 0;
		pwm_set_irq0_enabled(AUDIO_SLICE, true);
		pwm_set_enabled(AUDIO_SLICE, true);
		return;
	}
#ifdef rp2350
	if ((tp = checkstring(cmdline, (unsigned char *)"SAMPLE")))
	{ // PLAY SAMPLE left%(), right%(), freq, A, D, S, R [, freq_R, A_R, D_R, S_R, R_R] [,interrupt]
		float freq_l, freq_r;
		getcsargs(&tp, 25); // this MUST be the first executable line in the function
		if (!(argc == 13 || argc == 15 || argc == 23 || argc == 25))
			StandardError(2);
		// Left channel (or both) parameters
		freq_l = getnumber(argv[4]);
		if (freq_l < 10.0 || freq_l > 48000.0)
			error("Invalid frequency 10.0 - 48000.0");
		int attack_ms_l = getint(argv[6], 0, 30000);
		int decay_ms_l = getint(argv[8], 0, 30000);
		int sustain_pct_l = getint(argv[10], 0, 100);
		int release_ms_l = getint(argv[12], 0, 30000);
		// Right channel parameters: use separate values if provided, otherwise copy left
		int has_right = (argc >= 23);
		float freq_r_val;
		int attack_ms_r, decay_ms_r, sustain_pct_r, release_ms_r;
		if (has_right)
		{
			freq_r_val = getnumber(argv[14]);
			if (freq_r_val < 10.0 || freq_r_val > 48000.0)
				error("Invalid frequency 10.0 - 48000.0");
			attack_ms_r = getint(argv[16], 0, 30000);
			decay_ms_r = getint(argv[18], 0, 30000);
			sustain_pct_r = getint(argv[20], 0, 100);
			release_ms_r = getint(argv[22], 0, 30000);
		}
		else
		{
			freq_r_val = freq_l;
			attack_ms_r = attack_ms_l;
			decay_ms_r = decay_ms_l;
			sustain_pct_r = sustain_pct_l;
			release_ms_r = release_ms_l;
		}
		freq_r = freq_r_val;
		// Interrupt is the last argument if argc is odd (15 or 25)
		char *routine = argc == 15 || argc == 25 ? PlayInt(argv[argc - 1]) : NULL;
		if (!(CurrentlyPlaying == P_NOTHING || CurrentlyPlaying == P_STOP || CurrentlyPlaying == P_WAVOPEN || CurrentlyPlaying == P_SAMPLE || CurrentlyPlaying == P_PAUSE_SAMPLE))
			PlayInUse();
		int64_t *a;
		int size = parseintegerarray(argv[0], &a, 1, 1, NULL, false, NULL) * 4;
		PlayArrays(argv, size);
		arraysize = size;
		PlaySetInt(routine);
		// Stop existing ISR before changing buffers/state (prevents glitch on restart), the note still heard faded out
		if (CurrentlyPlaying == P_SAMPLE || CurrentlyPlaying == P_PAUSE_SAMPLE)
			AudioStopInterrupt();
		// Save the number of int64 elements as the waveform cycle length
		sample_cycle_len = arraysize / 4;
		// Use a fixed output sample rate with audiorepeat=1 so each buffer sample
		// is clocked out once. Phase accumulators in readsamplearray() step
		// through each channel's waveform table at the correct rate.
		audiorepeat = 1;
		float maxfreq = (freq_l > freq_r) ? freq_l : freq_r;
		float actualrate = 44100.0f;
		if (maxfreq > actualrate / 2.0f)
			actualrate = maxfreq * 2.5f; // ensure Nyquist headroom
		// Phase increment per output sample (16.16 fixed-point) per channel
		sample_phase_inc[0] = (uint32_t)((float)sample_cycle_len * freq_l / actualrate * 65536.0f);
		sample_phase_inc[1] = (uint32_t)((float)sample_cycle_len * freq_r / actualrate * 65536.0f);
		sample_phase[0] = 0;
		sample_phase[1] = 0;
		// Pre-compute ADSR rates per channel (16.16 fixed-point per-sample increments)
		int ticks_per_ms = (int)(actualrate / 1000.0f);
		if (ticks_per_ms < 1)
			ticks_per_ms = 1;
		// Left channel ADSR
		{
			int32_t sustain_val = mapping[sustain_pct_l];
			adsr_attack_inc[0] = attack_ms_l > 0 ? (2000 << 16) / (attack_ms_l * ticks_per_ms) : (2000 << 16);
			adsr_decay_dec[0] = decay_ms_l > 0 ? ((2000 - sustain_val) << 16) / (decay_ms_l * ticks_per_ms) : ((2000 - sustain_val) << 16);
			adsr_sustain_level[0] = sustain_val << 16;
			adsr_release_dec[0] = release_ms_l > 0 ? (adsr_sustain_level[0] > 0 ? adsr_sustain_level[0] / (release_ms_l * ticks_per_ms) : (2000 << 16)) : (2000 << 16);
			if (adsr_attack_inc[0] < 1)
				adsr_attack_inc[0] = 1;
			if (adsr_decay_dec[0] < 1 && (2000 - sustain_val) > 0)
				adsr_decay_dec[0] = 1;
			if (adsr_release_dec[0] < 1 && sustain_val > 0)
				adsr_release_dec[0] = 1;
		}
		// Right channel ADSR
		{
			int32_t sustain_val = mapping[sustain_pct_r];
			adsr_attack_inc[1] = attack_ms_r > 0 ? (2000 << 16) / (attack_ms_r * ticks_per_ms) : (2000 << 16);
			adsr_decay_dec[1] = decay_ms_r > 0 ? ((2000 - sustain_val) << 16) / (decay_ms_r * ticks_per_ms) : ((2000 - sustain_val) << 16);
			adsr_sustain_level[1] = sustain_val << 16;
			adsr_release_dec[1] = release_ms_r > 0 ? (adsr_sustain_level[1] > 0 ? adsr_sustain_level[1] / (release_ms_r * ticks_per_ms) : (2000 << 16)) : (2000 << 16);
			if (adsr_attack_inc[1] < 1)
				adsr_attack_inc[1] = 1;
			if (adsr_decay_dec[1] < 1 && (2000 - sustain_val) > 0)
				adsr_decay_dec[1] = 1;
			if (adsr_release_dec[1] < 1 && sustain_val > 0)
				adsr_release_dec[1] = 1;
		}
		adsr_phase[0] = ADSR_ATTACK;
		adsr_phase[1] = ADSR_ATTACK;
		adsr_level[0] = 0;
		adsr_level[1] = 0;
		sample_looping = 1;
		setrate((int)actualrate);
		FreeMemorySafe((void **)&sbuff1);
		FreeMemorySafe((void **)&sbuff2);
		sbuff1 = GetMemory(WAV_BUFFER_SIZE);
		sbuff2 = GetMemory(WAV_BUFFER_SIZE);
		ubuff1 = (uint16_t *)sbuff1;
		ubuff2 = (uint16_t *)sbuff2;
		mono = 0;
		g_buff1 = (int16_t *)sbuff1;
		g_buff2 = (int16_t *)sbuff2;
		bcount[2] = 0;
		playreadcomplete = 0;
		bcount[1] = (volatile unsigned int)readsamplearray(sbuff1);
		if (AUDIO_SIGNED16)
			i2sconvert((drwav_int16 *)sbuff1, (drwav_int16 *)sbuff1, bcount[1]);
		else
			iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
		wav_filesize = bcount[1];
		CurrentlyPlaying = P_SAMPLE;
		swingbuf = 1;
		nextbuf = 2;
		ppos = 0;
		pwm_set_irq0_enabled(AUDIO_SLICE, true);
		pwm_set_enabled(AUDIO_SLICE, true);
		return;
	}
	if (checkstring(cmdline, (unsigned char *)"RELEASE"))
	{ // PLAY RELEASE - trigger ADSR release phase on both channels
		if (CurrentlyPlaying != P_SAMPLE && CurrentlyPlaying != P_PAUSE_SAMPLE)
			error("Not playing a sample");
		adsr_phase[0] = ADSR_RELEASE;
		adsr_phase[1] = ADSR_RELEASE;
		return;
	}
#endif
	if ((tp = checkstring(cmdline, (unsigned char *)"BBC SOUND")))
	{ // PLAY BBC SOUND channel, amplitude, pitch, duration - the BBC Micro's SOUND statement (AudioBBC.c)
		int chan, amp, pitch, dur;
		getcsargs(&tp, 7); // this MUST be the first executable line in the function
		if (argc != 7)
			StandardError(2);
		chan = getint(argv[0], 0, 0xFFFF); // &HSFC: sync count, flush bit, channel
		amp = getint(argv[2], -15, 16);	   // -15..0 volume, 1..16 envelope number
		pitch = getint(argv[4], 0, 255);
		dur = getint(argv[6], 0, 255);
		if (!(CurrentlyPlaying == P_NOTHING || CurrentlyPlaying == P_BBC || CurrentlyPlaying == P_PAUSE_BBC || CurrentlyPlaying == P_STOP || CurrentlyPlaying == P_WAVOPEN))
			error("Sound output in use for $", PlayingStr[CurrentlyPlaying]);
		if (CurrentlyPlaying == P_BBC || CurrentlyPlaying == P_PAUSE_BBC)
		{
			// The engine is running: queue the note, and if the channel's queue is
			// full wait for a slot as the BBC did.  routinechecks() keeps the swing
			// buffers fed so the queue drains; CheckAbort() lets Ctrl-C out.  A
			// paused engine never drains, so that is an error rather than a hang.
			while (BBCSoundQueue(chan, amp, pitch, dur))
			{
				if (CurrentlyPlaying != P_BBC)
					error("Sound queue full");
				CheckAbort();
				routinechecks();
			}
			if (playreadcomplete)
			{
				// The engine had run dry and was draining towards a stop: clear the
				// end-of-stream flag and re-enable the IRQ, as a repeated PLAY TONE does
				playreadcomplete = 0;
				wav_filesize = 1;
				pwm_set_irq0_enabled(AUDIO_SLICE, true);
			}
			return;
		}
		// Start the engine with this note as its first
		WAV_fnbr = 0;
		WAVInterrupt = NULL; // a finished PLAY WAV's handler must not re-fire when this stops
		BBCSoundReset();
		BBCSoundQueue(chan, amp, pitch, dur);
		mono = 0;
		audiorepeat = 1;
		setrate(PWM_FREQ);
		if (AUDIO_USES_VS1053)
			playimmediatevs1053(P_BBC);
		FreeMemorySafe((void **)&sbuff1);
		FreeMemorySafe((void **)&sbuff2);
		sbuff1 = GetMemory(BBC_BUFFER_SIZE);
		sbuff2 = GetMemory(BBC_BUFFER_SIZE);
		ubuff1 = (uint16_t *)sbuff1;
		ubuff2 = (uint16_t *)sbuff2;
		g_buff1 = (int16_t *)sbuff1;
		g_buff2 = (int16_t *)sbuff2;
		// Prime buffer 1
		bcount[1] = bcount[2] = 0;
		ppos = 0;
		swingbuf = 1;
		nextbuf = 2;
		playreadcomplete = 0;
		fillBBCSwing(1);
		CurrentlyPlaying = P_BBC;
		pwm_set_irq0_enabled(AUDIO_SLICE, true);
		pwm_set_enabled(AUDIO_SLICE, true);
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"BBC ENVELOPE")))
	{ // PLAY BBC ENVELOPE n, T, PI1, PI2, PI3, PN1, PN2, PN3, AA, AD, AS, AR, ALA, ALD
		uint8_t e[14];
		int i;
		getcsargs(&tp, 27); // this MUST be the first executable line in the function
		if (argc != 27)
			StandardError(2);
		// Ranges: n 1-16; T 0-255 (bit 7 set = pitch envelope does not repeat); PI1-3
		// -128..127 pitch change per step; PN1-3 0-255 steps per section; AA, AD, AS,
		// AR -127..127 amplitude change per step; ALA, ALD 0-126 target levels.
		static const int16_t lim[14][2] = {{1, 16}, {0, 255}, {-128, 127}, {-128, 127}, {-128, 127}, {0, 255}, {0, 255}, {0, 255}, {-127, 127}, {-127, 127}, {-127, 127}, {-127, 127}, {0, 126}, {0, 126}};
		for (i = 0; i < 14; i++)
			e[i] = (uint8_t)getint(argv[i * 2], lim[i][0], lim[i][1]);
		BBCEnvelope(e);
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"SOUND")))
	{ // PLAY SOUND channel, type, position, frequency, volume
		float f_in, PhaseM;
		int c, channel, left, right, vol, local_sound_v_left = 0, local_sound_v_right = 0;
		uint16_t *mode, *lastleft = NULL, *lastright = NULL, *local_sound_mode_left = (uint16_t *)nulltable, *local_sound_mode_right = (uint16_t *)nulltable;
		// get the command line arguments
		getcsargs(&tp, 9); // this MUST be the first executable line in the function
		if (!(argc == 9 || argc == 7 || argc == 5))
			StandardError(2);
		if (checkstring(argv[4], (unsigned char *)"O") == NULL && argc == 5)
			StandardError(2);
		channel = getint(argv[0], 1, MAXSOUNDS) - 1;
		c = SoundLetter(argv[2], "LRBM");
		if (c == 0)
			error("Position must be L, R, or B");
		left = c != 'R';
		right = c != 'L';
		int letter = SoundLetter(argv[4], "OQTWSPNU");
		f_in = 10.0;
		if (argc >= 7)
			f_in = getnumber(argv[6]);
		// get the arguments
		if (f_in < 1.0 || f_in > 20000.0)
			error("Valid is 1Hz to 20KHz");
		vol = (argc == 9 ? getint(argv[8], 0, 100 / MAXSOUNDS) : 25) * 41 / (100 / MAXSOUNDS);
		if (!(CurrentlyPlaying == P_NOTHING || CurrentlyPlaying == P_SOUND || CurrentlyPlaying == P_PAUSE_SOUND || CurrentlyPlaying == P_STOP || CurrentlyPlaying == P_WAVOPEN))
			PlayInUse();
		mode = SoundType(letter);
		lastleft = local_sound_mode_left = (uint16_t *)sound_mode_left[channel];
		lastright = local_sound_mode_right = (uint16_t *)sound_mode_right[channel];
		if (left)
			local_sound_mode_left = mode;
		if (right)
			local_sound_mode_right = mode;
		if ((local_sound_mode_left == usertable || local_sound_mode_right == usertable) && usertable == NULL)
			error("Not loaded");
		WAV_fnbr = 0;
		if (left)
		{
			if (!(local_sound_mode_left == whitenoise)) // the new waveform, not the channel's old one
			{
				PhaseM = f_in / (float)PWM_FREQ * 4096.0;
			}
			else
			{
				PhaseM = f_in;
			}
			if (lastleft != local_sound_mode_left)
			{
				if (!AUDIO_USES_VS1053)
					rampvolume(1, 0, channel, 0);
				sound_PhaseAC_left[channel] = 0.0;
			}
			sound_PhaseM_left[channel] = PhaseM;
			local_sound_v_left = vol;
		}
		if (right)
		{
			if (!(local_sound_mode_right == whitenoise)) // the new waveform, not the channel's old one
			{
				PhaseM = f_in / (float)PWM_FREQ * 4096.0;
			}
			else
			{
				PhaseM = f_in;
			}
			if (lastright != local_sound_mode_right)
			{
				if (!AUDIO_USES_VS1053)
					rampvolume(0, 1, channel, 0);
				sound_PhaseAC_right[channel] = 0.0;
			}
			sound_PhaseM_right[channel] = PhaseM;
			local_sound_v_right = vol;
		}
		if (left && right && local_sound_v_left == local_sound_v_right && sound_v_left[channel] == sound_v_right[channel] && !AUDIO_USES_VS1053)
			rampvolume(1, 1, channel, local_sound_v_left);
		else
		{
			if (left && !AUDIO_USES_VS1053)
				rampvolume(1, 0, channel, local_sound_v_left);
			if (right && !AUDIO_USES_VS1053)
				rampvolume(0, 1, channel, local_sound_v_right);
		}
		if (left)
			sound_mode_left[channel] = local_sound_mode_left;
		if (right)
			sound_mode_right[channel] = local_sound_mode_right;
		if (!(CurrentlyPlaying == P_SOUND || CurrentlyPlaying == P_PAUSE_SOUND))
		{
			audiorepeat = 1; // as PLAY TONE (#145)
			setrate(PWM_FREQ);
			if (AUDIO_USES_VS1053)
				playimmediatevs1053(P_SOUND);
			FreeMemorySafe((void **)&sbuff1);
			FreeMemorySafe((void **)&sbuff2);
			sbuff1 = GetMemory(SOUND_BUFFER_SIZE);
			sbuff2 = GetMemory(SOUND_BUFFER_SIZE);
			ubuff1 = (uint16_t *)sbuff1;
			ubuff2 = (uint16_t *)sbuff2;
			g_buff1 = (int16_t *)sbuff1;
			g_buff2 = (int16_t *)sbuff2;
			// Prime buffer 1 with sound samples
			bcount[1] = bcount[2] = 0;
			ppos = 0;
			swingbuf = 1;
			nextbuf = 2;
			playreadcomplete = 0;
			if (AUDIO_USES_VS1053)
				bcount[1] = fillSoundBuffer(sbuff1, SOUND_BUFFER_SIZE) * 2; // bytes for VS1053
			else
				bcount[1] = fillSoundBuffer(sbuff1, SOUND_BUFFER_SIZE);
			wav_filesize = bcount[1];
			CurrentlyPlaying = P_SOUND;
			pwm_set_irq0_enabled(AUDIO_SLICE, true);
			pwm_set_enabled(AUDIO_SLICE, true);
		}
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"WAV")))
	{
		char *p;
		int FatFSFileSystemSave = FatFSFileSystem;
		int i __attribute((unused)) = 0;
		getcsargs(&tp, 3); // this MUST be the first executable line in the function
		if (!(argc == 1 || argc == 3))
			StandardError(2);
		p = (char *)getFstring(argv[0]); // get the file name
		char *routine = argc == 3 ? PlayInt(argv[2]) : NULL;
		PlayFree();
		char q[FF_MAX_LFN] = {0};
		getfullfilename(p, q);
		if (!InitSDCard())
			return;
		PlaySetInt(routine);
		{
			FRESULT fr;
			FILINFO fno;
			int i;
			/* A directory on the SD card or a USB drive, named with its drive
			   letter or on the current drive: ExistsDir takes the drive from the
			   argument, so "B:/music" plays from A: as well, and q is the path
			   on that drive. */
			q[0] = 0; /* for a bare name getfullfilename builds on what q holds, so start it empty */
			if (ExistsDir(p, q, &i) == 1 && i != 0)
			{
				FatFSFileSystem = i;
				alist = GetMemory(sizeof(a_flist) * MAXALBUM);
				trackstoplay = 0;
				trackplaying = 0;
				DIR djd;
				djd.pat = "*.wav";
				if (!CurrentLinePtr)
					MMPrintString("Directory found - commencing player\r\n");
				FSerror = f_opendir(&djd, q);
				for (;;)
				{
					fr = f_readdir(&djd, &fno);
					if (fr != FR_OK || fno.fname[0] == 0)
						break; /* Break on error or end of dir */
					// Get a directory item
					if (pattern_matching(djd.pat, fno.fname, 0, 0))
					{
						// Get a directory item
						alist[trackstoplay].fn[0] =
#if defined(USBKEYBOARD) && defined(rp2350)
							(FatFSFileSystem == 2) ? 'C' : 'B';
#else
							'B';
#endif
						alist[trackstoplay].fn[1] = ':';
						alist[trackstoplay].fn[2] = 0;
						strcat(alist[trackstoplay].fn, q);
						strcat(alist[trackstoplay].fn, "/");
						strcat(alist[trackstoplay].fn, fno.fname);
						str_replace(alist[trackstoplay].fn, "//", "/", 3);
						str_replace(alist[trackstoplay].fn, "/./", "/", 3);
						if (!CurrentLinePtr)
						{
							MMPrintString(fno.fname);
							PRet();
						}
						trackstoplay++;
						if (trackstoplay == MAXALBUM)
							break;
					}
				}
				trackstoplay--;
				f_closedir(&djd);
				wavcallback(alist[trackplaying].fn);
				return;
			}
			FatFSFileSystem = FatFSFileSystemSave;
		}
		// open the file
		trackstoplay = 0;
		trackplaying = 0;
		memset(q, 0, sizeof(q));
		getfullfilename(p, q);
		memmove(&q[2], q, strlen(q));
		q[1] = ':';
		q[0] = FatFSFileSystem == 0 ? 'A' : (FatFSFileSystem == 1 ? 'B' : 'C');
		wavcallback(q);
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"FLAC")))
	{
		char *p;
		int FatFSFileSystemSave = FatFSFileSystem;
		int i __attribute((unused)) = 0;
		getcsargs(&tp, 3); // this MUST be the first executable line in the function
		if (!(argc == 1 || argc == 3))
			StandardError(2);
		p = (char *)getFstring(argv[0]); // get the file name
		char *routine = argc == 3 ? PlayInt(argv[2]) : NULL;
		PlayFree();
		char q[FF_MAX_LFN] = {0};
		getfullfilename(p, q);
		if (!InitSDCard())
			return;
		PlaySetInt(routine);
		{
			FRESULT fr;
			FILINFO fno;
			int i;
			/* A directory on the SD card or a USB drive, named with its drive
			   letter or on the current drive: ExistsDir takes the drive from the
			   argument, so "B:/music" plays from A: as well, and q is the path
			   on that drive. */
			q[0] = 0; /* for a bare name getfullfilename builds on what q holds, so start it empty */
			if (ExistsDir(p, q, &i) == 1 && i != 0)
			{
				FatFSFileSystem = i;
				alist = GetMemory(sizeof(a_flist) * MAXALBUM);
				trackstoplay = 0;
				trackplaying = 0;
				DIR djd;
				djd.pat = "*.flac";
				if (!CurrentLinePtr)
					MMPrintString("Directory found - commencing player\r\n");
				FSerror = f_opendir(&djd, q);
				for (;;)
				{
					fr = f_readdir(&djd, &fno);
					if (fr != FR_OK || fno.fname[0] == 0)
						break; /* Break on error or end of dir */
					// Get a directory item
					if (pattern_matching(djd.pat, fno.fname, 0, 0))
					{
						// Get a directory item
						alist[trackstoplay].fn[0] =
#if defined(USBKEYBOARD) && defined(rp2350)
							(FatFSFileSystem == 2) ? 'C' : 'B';
#else
							'B';
#endif
						alist[trackstoplay].fn[1] = ':';
						alist[trackstoplay].fn[2] = 0;
						strcat(alist[trackstoplay].fn, q);
						strcat(alist[trackstoplay].fn, "/");
						strcat(alist[trackstoplay].fn, fno.fname);
						str_replace(alist[trackstoplay].fn, "//", "/", 3);
						str_replace(alist[trackstoplay].fn, "/./", "/", 3);
						if (!CurrentLinePtr)
						{
							MMPrintString(fno.fname);
							PRet();
						}
						trackstoplay++;
						if (trackstoplay == MAXALBUM)
							break;
					}
				}
				trackstoplay--;
				f_closedir(&djd);
				flaccallback(alist[trackplaying].fn);
				return;
			}
			FatFSFileSystem = FatFSFileSystemSave;
		}
		// open the file
		trackstoplay = 0;
		trackplaying = 0;
		memset(q, 0, sizeof(q));
		getfullfilename(p, q);
		memmove(&q[2], q, strlen(q));
		q[1] = ':';
		q[0] = FatFSFileSystem == 0 ? 'A' : (FatFSFileSystem == 1 ? 'B' : 'C');
		flaccallback(q);
		return;
	}
#if !defined(NOVS1053)
	if ((tp = checkstring(cmdline, (unsigned char *)"NOTE")))
	{
		if (!Option.AUDIO_MISO_PIN)
			error("Only available with VS1053 audio");
		if (!midienabled)
			error("Midi output not enabled");
		unsigned char *xp;
		if ((xp = checkstring(tp, (unsigned char *)"ON")))
		{
			getcsargs(&xp, 5);
			if (!(argc == 5))
				SyntaxError();
			;
			uint8_t channel = getint(argv[0], 0, 15);
			uint8_t note = getint(argv[2], 0, 127);
			uint8_t velocity = getint(argv[4], 0, 127);
			noteOn(channel, note, velocity);
		}
		else if ((xp = checkstring(tp, (unsigned char *)"OFF")))
		{
			getcsargs(&xp, 5);
			if (!(argc == 5 || argc == 3))
				SyntaxError();
			;
			uint8_t channel = getint(argv[0], 0, 15);
			uint8_t note = getint(argv[2], 0, 127);
			uint8_t velocity = 0;
			if (argc == 5)
				velocity = getint(argv[4], 0, 127);
			noteOff(channel, note, velocity);
		}
		else
			SyntaxError();
		;
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"STREAM")))
	{
		getcsargs(&tp, 5);
		if (!(argc == 5))
			SyntaxError();
		;
		if (!Option.AUDIO_MISO_PIN)
			error("Only available with VS1053 audio");
		PlayFree();
		WAVInterrupt = NULL;
		WAVcomplete = 0;
		if (XDCS != -1)
			error("VS1053 already open");
		void *ptr1 = NULL;
		int64_t *aint;
		streamsize = parseintegerarray(argv[0], &aint, 1, 1, NULL, true, NULL) * 8;
		RequireGlobal(aint); // read by the audio interrupt
		streambuffer = (char *)aint;
		ptr1 = findvar(argv[2], V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
		RequireGlobal(ptr1); // written by the audio interrupt
		if (VREC(g_VarIndex)->type & T_INT)
		{
			if (DimIsAllocated(RAW_DIM((*VREC(g_VarIndex)), 0)))
				error("Argument 2 must be an integer");
			streamreadpointer = (int *)ptr1;
		}
		else
			error("Argument 2 must be an integer");
		ptr1 = findvar(argv[4], V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
		RequireGlobal(ptr1); // read by the audio interrupt
		if (VREC(g_VarIndex)->type & T_INT)
		{
			if (DimIsAllocated(RAW_DIM((*VREC(g_VarIndex)), 0)))
				error("Argument 3 must be an integer");
			streamwritepointer = (int *)ptr1;
		}
		else
			error("Argument 3 must be an integer");
		XCS = PinDef[Option.AUDIO_CS_PIN].GPno;
		XDCS = PinDef[Option.AUDIO_DCS_PIN].GPno;
		DREQ = PinDef[Option.AUDIO_DREQ_PIN].GPno;
		XRST = PinDef[Option.AUDIO_RESET_PIN].GPno;
		VS1053(XCS, XDCS, DREQ, XRST);
		switchToMp3Mode();
		loadDefaultVs1053Patches();
		setVolumes(vol_left, vol_right);
		MMPrintString("Stream output enabled\r\n");
		playreadcomplete = 0;
		CurrentlyPlaying = P_STREAM;
		setrate(16000); // 16KHz should be fast enough
		pwm_set_irq0_enabled(AUDIO_SLICE, true);
		pwm_set_enabled(AUDIO_SLICE, true);
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"MIDI")))
	{
		unsigned char *xp;
		if ((xp = checkstring(tp, (unsigned char *)"CMD")))
		{
			getcsargs(&xp, 5);
			if (!midienabled)
				error("Midi output not enabled");
			if (!(argc == 5 || argc == 3))
				SyntaxError();
			;
			uint8_t cmd = getint(argv[0], 128, 255);
			uint8_t data1 = getint(argv[2], 0, 127);
			uint8_t data2 = 0;
			if (argc == 5)
				data2 = getint(argv[4], 0, 127);
			talkMIDI(cmd, data1, data2);
			return;
		}
		if ((xp = checkstring(tp, (unsigned char *)"TEST")))
		{
			getcsargs(&xp, 1);
			if (!midienabled)
				error("Midi output not enabled");
			miditest(getint(argv[0], 1, 3));
			return;
		}
		if (!Option.AUDIO_MISO_PIN)
			error("Only available with VS1053 audio");
		PlayFree();
		WAVInterrupt = NULL;
		WAVcomplete = 0;
		XCS = PinDef[Option.AUDIO_CS_PIN].GPno;
		XDCS = PinDef[Option.AUDIO_DCS_PIN].GPno;
		DREQ = PinDef[Option.AUDIO_DREQ_PIN].GPno;
		XRST = PinDef[Option.AUDIO_RESET_PIN].GPno;
		VS1053(XCS, XDCS, DREQ, XRST);
		setVolumes(vol_left, vol_right);
		midienabled = 1;
		miditest(0);
		if (!CurrentLinePtr)
			MMPrintString("Real Time MIDI mode enabled\r\n");
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"MIDIFILE")))
	{
		char *p;
		int i __attribute((unused)) = 0;
		getcsargs(&tp, 3); // this MUST be the first executable line in the function
		if (!(argc == 1 || argc == 3))
			StandardError(2);
		if (!Option.AUDIO_MISO_PIN)
			error("Only available with VS1053 audio");
		p = (char *)getFstring(argv[0]); // get the file name
		char *routine = argc == 3 ? PlayInt(argv[2]) : NULL;
		PlayFree();
		if (!InitSDCard())
			return;
		char q[FF_MAX_LFN] = {0};
		getfullfilename(p, q);
		PlaySetInt(routine);
		{
			FRESULT fr;
			FILINFO fno;
			int i;
			/* A directory on the SD card or a USB drive, named with its drive
			   letter or on the current drive: ExistsDir takes the drive from the
			   argument, so "B:/music" plays from A: as well, and q is the path
			   on that drive. */
			q[0] = 0; /* for a bare name getfullfilename builds on what q holds, so start it empty */
			if (ExistsDir(p, q, &i) == 1 && i != 0)
			{
				FatFSFileSystem = i;
				alist = GetMemory(sizeof(a_flist) * MAXALBUM);
				trackstoplay = 0;
				trackplaying = 0;
				DIR djd;
				djd.pat = "*.mid";
				if (!CurrentLinePtr)
					MMPrintString("Directory found - commencing player\r\n");
				FSerror = f_opendir(&djd, q);
				for (;;)
				{
					fr = f_readdir(&djd, &fno);
					if (fr != FR_OK || fno.fname[0] == 0)
						break; /* Break on error or end of dir */
					// Get a directory item
					if (pattern_matching(djd.pat, fno.fname, 0, 0))
					{
						// Get a directory item
						alist[trackstoplay].fn[0] =
#if defined(USBKEYBOARD) && defined(rp2350)
							(FatFSFileSystem == 2) ? 'C' : 'B';
#else
							'B';
#endif
						alist[trackstoplay].fn[1] = ':';
						alist[trackstoplay].fn[2] = 0;
						strcat(alist[trackstoplay].fn, q);
						strcat(alist[trackstoplay].fn, "/");
						strcat(alist[trackstoplay].fn, fno.fname);
						str_replace(alist[trackstoplay].fn, "//", "/", 3);
						str_replace(alist[trackstoplay].fn, "/./", "/", 3);
						if (!CurrentLinePtr)
						{
							MMPrintString(fno.fname);
							PRet();
						}
						trackstoplay++;
						if (trackstoplay == MAXALBUM)
							break;
					}
				}
				trackstoplay--;
				f_closedir(&djd);
				midicallback(alist[trackplaying].fn);
				return;
			}
		}
		// open the file
		trackstoplay = 0;
		trackplaying = 0;
		memset(q, 0, sizeof(q));
		getfullfilename(p, q);
		memmove(&q[2], q, strlen(q));
		q[1] = ':';
		q[0] = FatFSFileSystem == 0 ? 'A' : (FatFSFileSystem == 1 ? 'B' : 'C');
		midicallback(q);
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"HALT")))
	{
		if (CurrentlyPlaying != P_MP3)
			error("Not playing an MP3");
		int fnbr = FindFreeFileNbr();
		char *buff = GetTempStrMemory();
		char *p = &WAVfilename[strlen(WAVfilename)];
		while (*p-- != '/')
		{
		}
		p += 2;
		strcpy(buff, "A:/");
		strcat(buff, p);
		str_replace(buff, ".mp3", ".mem", 1);
		str_replace(buff, ".MP3", ".mem", 1);
		str_replace(buff, ".Mp3", ".mem", 1);
		str_replace(buff, ".mP3", ".mem", 1);
		if (!BasicFileOpen(buff, fnbr, FA_WRITE | FA_CREATE_ALWAYS))
			return;
		int i;
		if (filesource[WAV_fnbr] == FLASHFILE)
			i = lfs_file_tell(&lfs, FileTable[WAV_fnbr].lfsptr) + 1; // the track, not the .mem file just opened
		else
			i = (*(FileTable[WAV_fnbr].fptr)).fptr + 1;
		i -= 418;
		if (i < 0)
			i = 0;
		IntToStr(buff, i, 10);
		FilePutData(buff, fnbr, strlen(buff));
		FilePutChar(',', fnbr);
		FilePutData(WAVfilename, fnbr, strlen(WAVfilename));
		FileClose(fnbr);
		CloseAudio(1);
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"CONTINUE")))
	{
		if (!Option.AUDIO_MISO_PIN)
			error("Only available with VS1053 audio");
		char *p = (char *)getFstring(tp);
		int fnbr = FindFreeFileNbr();
		char *buff = GetTempStrMemory();
		if (strchr(p, '/') || strchr(p, ':') || strchr(p, '\\') || strchr(p, '.'))
			error("Track name");
		strcpy(buff, "A:/");
		strcat(buff, p);
		strcat(buff, ".mem");
		if (!ExistsFile(buff))
			error("Track name");
		if (!BasicFileOpen(buff, fnbr, FA_READ))
			return;
		memset(buff, 0, STRINGSIZE);
		lfs_file_read(&lfs, FileTable[fnbr].lfsptr, buff, 255);
		FileClose(fnbr);
		p = strchr(buff, ',');
		p++;
		int num = atoi(buff);
		WAVInterrupt = NULL;
		WAVcomplete = 0;
		trackstoplay = 0;
		trackplaying = 0;
		mp3callback(p, num);
		return;
	}
#endif
	if ((tp = checkstring(cmdline, (unsigned char *)"MP3")))
	{
		char *p;
		int FatFSFileSystemSave = FatFSFileSystem;
		int i __attribute((unused)) = 0;
		getcsargs(&tp, 3); // this MUST be the first executable line in the function
		if (!(argc == 1 || argc == 3))
			StandardError(2);
#ifndef rp2350
		if (!AUDIO_USES_VS1053)
			error("Only available with VS1053 audio");
#else
		if (Option.CPU_Speed < 200000 && !AUDIO_USES_VS1053)
			error("CPUSPEED >=200000 for MP3 playback");
#endif
		p = (char *)getFstring(argv[0]); // get the file name
		char *routine = argc == 3 ? PlayInt(argv[2]) : NULL;
		PlayFree();
		char q[FF_MAX_LFN] = {0};
		getfullfilename(p, q);
		if (!InitSDCard())
			return;
		PlaySetInt(routine);
		{
			FRESULT fr;
			FILINFO fno;
			int i;
			/* A directory on the SD card or a USB drive, named with its drive
			   letter or on the current drive: ExistsDir takes the drive from the
			   argument, so "B:/music" plays from A: as well, and q is the path
			   on that drive. */
			q[0] = 0; /* for a bare name getfullfilename builds on what q holds, so start it empty */
			if (ExistsDir(p, q, &i) == 1 && i != 0)
			{
				FatFSFileSystem = i;
				alist = GetMemory(sizeof(a_flist) * MAXALBUM);
				trackstoplay = 0;
				trackplaying = 0;
				DIR djd;
				djd.pat = "*.mp3";
				if (!CurrentLinePtr)
					MMPrintString("Directory found - commencing player\r\n");
				FSerror = f_opendir(&djd, q);
				for (;;)
				{
					fr = f_readdir(&djd, &fno);
					if (fr != FR_OK || fno.fname[0] == 0)
						break; /* Break on error or end of dir */
					// Get a directory item
					if (pattern_matching(djd.pat, fno.fname, 0, 0))
					{
						// Get a directory item
						alist[trackstoplay].fn[0] =
#if defined(USBKEYBOARD) && defined(rp2350)
							(FatFSFileSystem == 2) ? 'C' : 'B';
#else
							'B';
#endif
						alist[trackstoplay].fn[1] = ':';
						alist[trackstoplay].fn[2] = 0;
						strcat(alist[trackstoplay].fn, q);
						strcat(alist[trackstoplay].fn, "/");
						strcat(alist[trackstoplay].fn, fno.fname);
						str_replace(alist[trackstoplay].fn, "//", "/", 3);
						str_replace(alist[trackstoplay].fn, "/./", "/", 3);
						if (!CurrentLinePtr)
						{
							MMPrintString(fno.fname);
							PRet();
						}
						trackstoplay++;
						if (trackstoplay == MAXALBUM)
							break;
					}
				}
				trackstoplay--;
				f_closedir(&djd);
				mp3callback(alist[trackplaying].fn, 0);
				return;
			}
			FatFSFileSystem = FatFSFileSystemSave;
		}
		// open the file
		trackstoplay = 0;
		trackplaying = 0;
		memset(q, 0, sizeof(q));
		getfullfilename(p, q);
		memmove(&q[2], q, strlen(q));
		q[1] = ':';
		q[0] = FatFSFileSystem == 0 ? 'A' : (FatFSFileSystem == 1 ? 'B' : 'C');
		mp3callback(q, 0);
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"MODFILE")))
	{
		getcsargs(&tp, 3); // this MUST be the first executable line in the function
		char *p;
		int i __attribute((unused)) = 0, fsize;
		p = (char *)getFstring(argv[0]); // get the file name
		char *routine = argc == 3 ? PlayInt(argv[2]) : NULL;
		PlayFree();
		modfilesamplerate = 22050;
#ifdef rp2350
		if (!(modbuff || PSRAMsize))
			error("Mod playback not enabled");
#else
		if (!(modbuff))
			error("Mod playback not enabled");
#endif
		if (!InitSDCard())
			return;
		FreeMemorySafe((void **)&sbuff1); // (left by one that failed)
		FreeMemorySafe((void **)&sbuff2);
		sbuff1 = GetMemory(MOD_BUFFER_SIZE);
		sbuff2 = GetMemory(MOD_BUFFER_SIZE);
		ubuff1 = (uint16_t *)sbuff1;
		ubuff2 = (uint16_t *)sbuff2;
		g_buff1 = (int16_t *)sbuff1;
		g_buff2 = (int16_t *)sbuff2;
		// open the file
		AppendDefaultExtension((char *)p, ".MOD");
		char q[FF_MAX_LFN] = {0};
		getfullfilename(p, q);
		memmove(&q[2], q, strlen(q));
		q[1] = ':';
		q[0] = FatFSFileSystem == 0 ? 'A' : (FatFSFileSystem == 1 ? 'B' : 'C');
		strcpy(WAVfilename, q);
		fsize = FileSize(p);
		WAV_fnbr = FindFreeFileNbr();
		if (!BasicFileOpen(p, WAV_fnbr, FA_READ))
			return;
		PlaySetInt(routine);
		noloop = argc == 3;
		i = 0;
		int alreadythere = 1;
#ifdef rp2350
		if (!PSRAMsize)
		{
#endif
			if (RoundUpK4(fsize) > ModBuffSize)
				error("File too large for modbuffer");
			char *check = modbuff;
			while (!FileEOF(WAV_fnbr))
			{
				if (*check++ != FileGetChar(WAV_fnbr))
				{
					alreadythere = 0;
					break;
				}
			}
#ifdef rp2350
		}
		else
		{
			modbuff = GetMemory(RoundUpK4(fsize));
			positionfile(WAV_fnbr, 0, false);
			char *r = modbuff;
			while (!FileEOF(WAV_fnbr))
			{
				*r++ = FileGetChar(WAV_fnbr);
			}
		}
#endif
		if (!alreadythere)
		{
			unsigned char *r = GetTempStrMemory();
			positionfile(WAV_fnbr, 0, false);
			uint32_t j = ModBuffStart;
			disable_interrupts_pico();
			safe_flash_range_erase(j, RoundUpK4(fsize));
			enable_interrupts_pico();
			while (!FileEOF(WAV_fnbr))
			{
				memset(r, 0, 256);
				for (i = 0; i < 256; i++)
				{
					if (FileEOF(WAV_fnbr))
						break;
					r[i] = FileGetChar(WAV_fnbr);
				}
				disable_interrupts_pico();
				safe_flash_range_program(j, (uint8_t *)r, 256);
				enable_interrupts_pico();
				routinechecks();
				j += 256;
			}
			FileClose(WAV_fnbr);
		}
		FileClose(WAV_fnbr);
		mcontext = GetMemory(sizeof(modcontext));
		hxcmod_init(mcontext);
		hxcmod_setcfg(mcontext, modfilesamplerate, 1, 1);
		hxcmod_load(mcontext, (void *)modbuff, fsize);
		if (!mcontext->mod_loaded)
			error("Load failed");
		if (!CurrentLinePtr)
		{
			MMPrintString("Playing ");
			MMPrintString((char *)mcontext->song.title);
			PRet();
		}
		if (AUDIO_USES_VS1053)
		{
			playvs1053(P_MOD);
			return;
		}
		else
		{
			hxcmod_fillbuffer(mcontext, (msample *)sbuff1, MOD_BUFFER_SIZE / 8, NULL, noloop);
		}
		wav_filesize = MOD_BUFFER_SIZE / 4;
		bcount[1] = MOD_BUFFER_SIZE / 4;
		bcount[2] = 0;
		if (AUDIO_SIGNED16)
			i2sconvert(g_buff1, (int16_t *)sbuff1, bcount[1]);
		else
			iconvert((uint16_t *)ubuff1, (int16_t *)sbuff1, bcount[1]);
		nchannels = 2;
		CurrentlyPlaying = P_MOD;
		swingbuf = 1;
		nextbuf = 2;
		ppos = 0;
		playreadcomplete = 0;
		setrate(44100);
		audiorepeat = 2;
		pwm_set_irq0_enabled(AUDIO_SLICE, true);
		pwm_set_enabled(AUDIO_SLICE, true);
		Timer1 = 500;
		while (Timer1)
		{
			checkWAVinput();
#ifdef PICOMITEWEB
			ProcessWeb(1);
#endif
			ProcessBT();
		}
		return;
	}
	if ((tp = checkstring(cmdline, (unsigned char *)"MODSAMPLE")))
	{
		ModSampleCommand(tp); // (above)
		return;
	}
	StandardError(36);
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

/******************************************************************************************
Timer interrupt.
Used to send data to the DAC
*******************************************************************************************/

/******************************************************************************************
Stop playing the music or toneb:

*******************************************************************************************/
void StopAudio(void)
{

#ifdef LOADER
	if (AppFill != NULL)
		AppSoundOff();
#endif
	if (CurrentlyPlaying != P_NOTHING)
	{
		int ramptime = 1000000 / PWM_FREQ - 1;
		AudioStopInterrupt(); // (a sound heard faded out first)
		uSec(100); //
		if (!(AUDIO_SIGNED16))
		{
			uint32_t rr, r = right;
			uint32_t ll, l = left;
			uint32_t m = 2000;
			l = m - l;
			r = m - r;
			for (int i = 100; i >= 0; i--)
			{
				ll = (uint32_t)((int)m - (int)l * i / 100);
				rr = (uint32_t)((int)m - (int)r * i / 100);
				AudioOutput(ll, rr);
				uSec(ramptime);
			}
			CurrentlyPlaying = P_STOP;
			uSec(ramptime * 2);
			setrate(PWM_FREQ);
		}
		ppos = 0;
		if (AUDIO_USES_VS1053 && (CurrentlyPlaying == P_TONE || CurrentlyPlaying == P_SOUND || CurrentlyPlaying == P_BBC))
			CurrentlyPlaying = P_WAVOPEN;
		else
			CurrentlyPlaying = P_NOTHING;
	}
	SoundPlay = 0;
}
// Fill a swing buffer with tone samples as signed 16-bit PCM stereo pairs.
// Returns the count of int16_t values written (always even, stereo pairs).
static int fillToneBuffer(char *buf, int bufsize)
{
	int16_t *samples = (int16_t *)buf;
	int max_samples = bufsize / (int)sizeof(int16_t);
	int n = 0;

	while (n < max_samples && SoundPlay > 0)
	{
		SoundPlay--;
		int16_t l = (int16_t)((SineTable[(int)PhaseAC_left] - 2000) * 16);
		int16_t r;
		if (mono)
		{
			r = l;
			PhaseAC_left = PhaseAC_left + PhaseM_left;
			if (PhaseAC_left >= 4096.0)
				PhaseAC_left -= 4096.0;
		}
		else
		{
			r = (int16_t)((SineTable[(int)PhaseAC_right] - 2000) * 16);
			PhaseAC_left = PhaseAC_left + PhaseM_left;
			PhaseAC_right = PhaseAC_right + PhaseM_right;
			if (PhaseAC_left >= 4096.0)
				PhaseAC_left -= 4096.0;
			if (PhaseAC_right >= 4096.0)
				PhaseAC_right -= 4096.0;
		}
		samples[n++] = l;
		samples[n++] = r;
	}

	if (SoundPlay == 0)
		playreadcomplete = 1;

	return n;
}
// Fill a swing buffer with mixed sound samples.
// For VS1053 (MISO): produces int16_t pairs using getsound modes 2/3, bcount is in bytes.
// For I2S: produces int16_t pairs using getsound modes 0/1.
// For PWM DAC: produces uint16_t pairs using getsound modes 0/1.
// Returns the count of int16_t (or uint16_t) values written.
#define SOUND_RAMP_INTERVAL 44 // step volume once per ~1ms at 44100Hz
static void step_sound_volumes(void)
{
	for (int i = 0; i < MAXSOUNDS; i++)
	{
		if (sound_v_left[i] < sound_v_target_left[i])
			sound_v_left[i]++;
		else if (sound_v_left[i] > sound_v_target_left[i])
			sound_v_left[i]--;
		if (sound_v_right[i] < sound_v_target_right[i])
			sound_v_right[i]++;
		else if (sound_v_right[i] > sound_v_target_right[i])
			sound_v_right[i]--;
	}
}
static int fillSoundBuffer(char *buf, int bufsize)
{
	static int noisedwellleft[MAXSOUNDS] = {0}, noisedwellright[MAXSOUNDS] = {0};
	static uint32_t noiseleft[MAXSOUNDS] = {0}, noiseright[MAXSOUNDS] = {0};
	int max_samples = bufsize / (int)sizeof(int16_t);
	int n = 0;
	int ramp_counter = 0;

	if (AUDIO_USES_VS1053)
	{
		int16_t *samples = (int16_t *)buf;
		while (n < max_samples)
		{
			if (++ramp_counter >= SOUND_RAMP_INTERVAL)
			{
				ramp_counter = 0;
				step_sound_volumes();
			}
			int i, j;
			int leftv = 0, rightv = 0, Lcount = 0, Rcount = 0;
			for (i = 0; i < MAXSOUNDS; i++)
			{
				Lcount++;
				if (sound_mode_left[i] != whitenoise)
				{
					sound_PhaseAC_left[i] = sound_PhaseAC_left[i] + sound_PhaseM_left[i];
					if (sound_PhaseAC_left[i] >= 4096.0)
						sound_PhaseAC_left[i] -= 4096.0;
					leftv += getsound(i, 2);
				}
				else
				{
					if (noisedwellleft[i] <= 0)
					{
						noisedwellleft[i] = sound_PhaseM_left[i];
						noiseleft[i] = rand() % 3800 + 100;
					}
					if (noisedwellleft[i])
						noisedwellleft[i]--;
					j = (int)noiseleft[i];
					leftv += j;
				}
				Rcount++;
				if (sound_mode_right[i] != whitenoise)
				{
					sound_PhaseAC_right[i] = sound_PhaseAC_right[i] + sound_PhaseM_right[i];
					if (sound_PhaseAC_right[i] >= 4096.0)
						sound_PhaseAC_right[i] -= 4096.0;
					rightv += getsound(i, 3);
				}
				else
				{
					if (noisedwellright[i] <= 0)
					{
						noisedwellright[i] = sound_PhaseM_right[i];
						noiseright[i] = rand() % 3800 + 100;
					}
					if (noisedwellright[i])
						noisedwellright[i]--;
					j = (int)noiseright[i];
					rightv += j;
				}
			}
			samples[n++] = (int16_t)(((leftv / Lcount) - 2000) * 16);
			samples[n++] = (int16_t)(((rightv / Rcount) - 2000) * 16);
		}
	}
	else if (AUDIO_SIGNED16)
	{
		int16_t *samples = (int16_t *)buf;
		while (n < max_samples)
		{
			if (++ramp_counter >= SOUND_RAMP_INTERVAL)
			{
				ramp_counter = 0;
				step_sound_volumes();
			}
			int i, j;
			int leftv = 0, rightv = 0;
			for (i = 0; i < MAXSOUNDS; i++)
			{
				if (sound_mode_left[i] != nulltable)
				{
					if (sound_mode_left[i] != whitenoise)
					{
						sound_PhaseAC_left[i] = sound_PhaseAC_left[i] + sound_PhaseM_left[i];
						if (sound_PhaseAC_left[i] >= 4096.0)
							sound_PhaseAC_left[i] -= 4096.0;
						leftv += getsound(i, 0);
					}
					else
					{
						if (noisedwellleft[i] <= 0)
						{
							noisedwellleft[i] = sound_PhaseM_left[i];
							noiseleft[i] = rand() % 3800 + 100;
						}
						if (noisedwellleft[i])
							noisedwellleft[i]--;
						j = (int)noiseleft[i];
						j = (j - 2000) * mapping[sound_v_left[i]] / 2000;
						leftv += j;
					}
				}
				if (sound_mode_right[i] != nulltable)
				{
					if (sound_mode_right[i] != whitenoise)
					{
						sound_PhaseAC_right[i] = sound_PhaseAC_right[i] + sound_PhaseM_right[i];
						if (sound_PhaseAC_right[i] >= 4096.0)
							sound_PhaseAC_right[i] -= 4096.0;
						rightv += getsound(i, 1);
					}
					else
					{
						if (noisedwellright[i] <= 0)
						{
							noisedwellright[i] = sound_PhaseM_right[i];
							noiseright[i] = rand() % 3800 + 100;
						}
						if (noisedwellright[i])
							noisedwellright[i]--;
						j = (int)noiseright[i];
						j = (j - 2000) * mapping[sound_v_right[i]] / 2000;
						rightv += j;
					}
				}
			}
			samples[n++] = (int16_t)(leftv * 16);
			samples[n++] = (int16_t)(rightv * 16);
		}
	}
	else
	{
		uint16_t *samples = (uint16_t *)buf;
		while (n < max_samples)
		{
			if (++ramp_counter >= SOUND_RAMP_INTERVAL)
			{
				ramp_counter = 0;
				step_sound_volumes();
			}
			int i, j;
			int leftv = 0, rightv = 0;
			for (i = 0; i < MAXSOUNDS; i++)
			{
				if (sound_mode_left[i] != nulltable)
				{
					if (sound_mode_left[i] != whitenoise)
					{
						sound_PhaseAC_left[i] = sound_PhaseAC_left[i] + sound_PhaseM_left[i];
						if (sound_PhaseAC_left[i] >= 4096.0)
							sound_PhaseAC_left[i] -= 4096.0;
						leftv += getsound(i, 0);
					}
					else
					{
						if (noisedwellleft[i] <= 0)
						{
							noisedwellleft[i] = sound_PhaseM_left[i];
							noiseleft[i] = rand() % 3800 + 100;
						}
						if (noisedwellleft[i])
							noisedwellleft[i]--;
						j = (int)noiseleft[i];
						j = (j - 2000) * mapping[sound_v_left[i]] / 2000;
						leftv += j;
					}
				}
				if (sound_mode_right[i] != nulltable)
				{
					if (sound_mode_right[i] != whitenoise)
					{
						sound_PhaseAC_right[i] = sound_PhaseAC_right[i] + sound_PhaseM_right[i];
						if (sound_PhaseAC_right[i] >= 4096.0)
							sound_PhaseAC_right[i] -= 4096.0;
						rightv += getsound(i, 1);
					}
					else
					{
						if (noisedwellright[i] <= 0)
						{
							noisedwellright[i] = sound_PhaseM_right[i];
							noiseright[i] = rand() % 3800 + 100;
						}
						if (noisedwellright[i])
							noisedwellright[i]--;
						j = (int)noiseright[i];
						j = (j - 2000) * mapping[sound_v_right[i]] / 2000;
						rightv += j;
					}
				}
			}
			samples[n++] = (uint16_t)(leftv + 2000);
			samples[n++] = (uint16_t)(rightv + 2000);
		}
	}

	return n;
}
/******************************************************************************************
 * Maintain the WAV sample buffer
 *******************************************************************************************/
void checkWAVinput(void)
{
	audio_checks();
	if (playreadcomplete == 1)
		return;
	if (swingbuf != nextbuf)
	{ // IR has moved to next buffer
		if (AUDIO_USES_VS1053)
		{
			if (CurrentlyPlaying == P_FLAC || CurrentlyPlaying == P_WAV || (CurrentlyPlaying == P_MP3 && AUDIO_USES_VS1053) || CurrentlyPlaying == P_MIDI)
			{
				if (swingbuf == 2)
				{
					bcount[1] = (volatile unsigned int)onRead(NULL, sbuff1, WAV_BUFFER_SIZE);
					wav_filesize = bcount[1];
				}
				else
				{
					bcount[2] = (volatile unsigned int)onRead(NULL, sbuff2, WAV_BUFFER_SIZE);
					wav_filesize = bcount[2];
				}
				nextbuf = swingbuf;
				diskchecktimer = DISKCHECKRATE;
			}
			else if (CurrentlyPlaying == P_MOD)
			{
				if (swingbuf == 2)
				{
					if (hxcmod_fillbuffer(mcontext, (msample *)sbuff1, WAV_BUFFER_SIZE / 4, NULL, noloop))
						playreadcomplete = 1;
					wav_filesize = WAV_BUFFER_SIZE;
					bcount[1] = WAV_BUFFER_SIZE;
				}
				else
				{
					if (hxcmod_fillbuffer(mcontext, (msample *)sbuff2, WAV_BUFFER_SIZE / 4, NULL, noloop))
						playreadcomplete = 1;
					wav_filesize = WAV_BUFFER_SIZE;
					bcount[2] = WAV_BUFFER_SIZE;
				}
				nextbuf = swingbuf;
			}
			else if (CurrentlyPlaying == P_TONE)
			{
				if (swingbuf == 2)
				{
					bcount[1] = fillToneBuffer(sbuff1, TONE_BUFFER_SIZE) * 2;
					wav_filesize = bcount[1];
				}
				else
				{
					bcount[2] = fillToneBuffer(sbuff2, TONE_BUFFER_SIZE) * 2;
					wav_filesize = bcount[2];
				}
				nextbuf = swingbuf;
			}
			else if (CurrentlyPlaying == P_SOUND)
			{
				if (swingbuf == 2)
				{
					bcount[1] = fillSoundBuffer(sbuff1, SOUND_BUFFER_SIZE) * 2;
					wav_filesize = bcount[1];
				}
				else
				{
					bcount[2] = fillSoundBuffer(sbuff2, SOUND_BUFFER_SIZE) * 2;
					wav_filesize = bcount[2];
				}
				nextbuf = swingbuf;
			}
			else if (CurrentlyPlaying == P_BBC)
			{
				fillBBCSwing(swingbuf == 2 ? 1 : 2);
				nextbuf = swingbuf;
			}
		}
		else
		{
			if (CurrentlyPlaying == P_FLAC)
			{
				if (swingbuf == 2)
				{
					bcount[1] = (volatile unsigned int)drflac_read_pcm_frames_s16(myflac, FLAC_BUFFER_SIZE / 4, (drwav_int16 *)sbuff1) * myflac->channels;
					if (AUDIO_SIGNED16)
						i2sconvert((drwav_int16 *)sbuff1, (drwav_int16 *)sbuff1, bcount[1]);
					else
						iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
					wav_filesize = bcount[1];
				}
				else
				{
					bcount[2] = (volatile unsigned int)drflac_read_pcm_frames_s16(myflac, FLAC_BUFFER_SIZE / 4, (drwav_int16 *)sbuff2) * myflac->channels;
					if (AUDIO_SIGNED16)
						i2sconvert((drwav_int16 *)sbuff2, (drwav_int16 *)sbuff2, bcount[2]);
					else
						iconvert(ubuff2, (int16_t *)sbuff2, bcount[2]);
					wav_filesize = bcount[2];
				}
				nextbuf = swingbuf;
#ifdef rp2350
			}
			else if (CurrentlyPlaying == P_MP3)
			{
				if (swingbuf == 2)
				{
					bcount[1] = drmp3_read_pcm_frames_s16(mymp3, MP3_BUFFER_SIZE / 4, (int16_t *)sbuff1) * mymp3->channels;
					if (!AUDIO_SIGNED16)
						iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
					else
						i2sconvert(g_buff1, (int16_t *)sbuff1, bcount[1]);
					wav_filesize = bcount[1];
				}
				else
				{
					bcount[2] = drmp3_read_pcm_frames_s16(mymp3, MP3_BUFFER_SIZE / 4, (int16_t *)sbuff2) * mymp3->channels;
					if (!AUDIO_SIGNED16)
						iconvert(ubuff2, (int16_t *)sbuff2, bcount[2]);
					else
						i2sconvert(g_buff2, (int16_t *)sbuff2, bcount[2]);
					wav_filesize = bcount[2];
				}
				nextbuf = swingbuf;
#endif
			}
			else if (CurrentlyPlaying == P_MOD)
			{
				if (swingbuf == 2)
				{
					if (hxcmod_fillbuffer(mcontext, (msample *)sbuff1, MOD_FRAMES, NULL, noloop))
						playreadcomplete = 1;
					wav_filesize = MOD_FRAMES * 2;
					bcount[1] = MOD_FRAMES * 2;
					if (AUDIO_SIGNED16)
						i2sconvert(g_buff1, (int16_t *)sbuff1, bcount[1]);
					else
						iconvert((uint16_t *)ubuff1, (int16_t *)sbuff1, bcount[1]);
				}
				else
				{
					if (hxcmod_fillbuffer(mcontext, (msample *)sbuff2, MOD_FRAMES, NULL, noloop))
						playreadcomplete = 1;
					wav_filesize = MOD_FRAMES * 2;
					bcount[2] = MOD_FRAMES * 2;
					if (AUDIO_SIGNED16)
						i2sconvert(g_buff2, (int16_t *)sbuff2, bcount[2]);
					else
						iconvert((uint16_t *)ubuff2, (int16_t *)sbuff2, bcount[2]);
				}
				nextbuf = swingbuf;
			}
			else if (CurrentlyPlaying == P_WAV)
			{
				if (swingbuf == 2)
				{
					bcount[1] = (volatile unsigned int)drwav_read_pcm_frames_s16(mywav, WAV_BUFFER_SIZE / 4, (drwav_int16 *)sbuff1) * mywav->channels;
					if (AUDIO_SIGNED16)
						i2sconvert(g_buff1, (drwav_int16 *)sbuff1, bcount[1]);
					else
						iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
					wav_filesize = bcount[1];
				}
				else
				{
					bcount[2] = (volatile unsigned int)drwav_read_pcm_frames_s16(mywav, WAV_BUFFER_SIZE / 4, (drwav_int16 *)sbuff2) * mywav->channels;
					if (AUDIO_SIGNED16)
						i2sconvert(g_buff2, (drwav_int16 *)sbuff2, bcount[2]);
					else
						iconvert(ubuff2, (int16_t *)sbuff2, bcount[2]);
					wav_filesize = bcount[2];
				}
				nextbuf = swingbuf;
				diskchecktimer = DISKCHECKRATE;
			}
			else if (CurrentlyPlaying == P_ARRAY)
			{
				if (swingbuf == 2)
				{
					bcount[1] = (volatile unsigned int)readarray(sbuff1);
					if (AUDIO_SIGNED16)
						i2sconvert((drwav_int16 *)sbuff1, (drwav_int16 *)sbuff1, bcount[1]);
					else
						iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
					wav_filesize = bcount[1];
				}
				else
				{
					bcount[2] = (volatile unsigned int)readarray(sbuff2);
					if (AUDIO_SIGNED16)
						i2sconvert((drwav_int16 *)sbuff2, (drwav_int16 *)sbuff2, bcount[2]);
					else
						iconvert(ubuff2, (int16_t *)sbuff2, bcount[2]);
					wav_filesize = bcount[2];
				}
				nextbuf = swingbuf;
			}
#ifdef rp2350
			else if (CurrentlyPlaying == P_SAMPLE)
			{
				if (swingbuf == 2)
				{
					bcount[1] = (volatile unsigned int)readsamplearray(sbuff1);
					if (AUDIO_SIGNED16)
						i2sconvert((drwav_int16 *)sbuff1, (drwav_int16 *)sbuff1, bcount[1]);
					else
						iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
					wav_filesize = bcount[1];
				}
				else
				{
					bcount[2] = (volatile unsigned int)readsamplearray(sbuff2);
					if (AUDIO_SIGNED16)
						i2sconvert((drwav_int16 *)sbuff2, (drwav_int16 *)sbuff2, bcount[2]);
					else
						iconvert(ubuff2, (int16_t *)sbuff2, bcount[2]);
					wav_filesize = bcount[2];
				}
				nextbuf = swingbuf;
			}
#endif
			else if (CurrentlyPlaying == P_TONE)
			{
				if (swingbuf == 2)
				{
					bcount[1] = fillToneBuffer(sbuff1, TONE_BUFFER_SIZE);
					if (AUDIO_SIGNED16)
						i2sconvert(g_buff1, (int16_t *)sbuff1, bcount[1]);
					else
						iconvert(ubuff1, (int16_t *)sbuff1, bcount[1]);
					wav_filesize = bcount[1];
				}
				else
				{
					bcount[2] = fillToneBuffer(sbuff2, TONE_BUFFER_SIZE);
					if (AUDIO_SIGNED16)
						i2sconvert(g_buff2, (int16_t *)sbuff2, bcount[2]);
					else
						iconvert(ubuff2, (int16_t *)sbuff2, bcount[2]);
					wav_filesize = bcount[2];
				}
				nextbuf = swingbuf;
			}
			else if (CurrentlyPlaying == P_SOUND)
			{
				if (swingbuf == 2)
				{
					bcount[1] = fillSoundBuffer(sbuff1, SOUND_BUFFER_SIZE);
					wav_filesize = bcount[1];
				}
				else
				{
					bcount[2] = fillSoundBuffer(sbuff2, SOUND_BUFFER_SIZE);
					wav_filesize = bcount[2];
				}
				nextbuf = swingbuf;
			}
			else if (CurrentlyPlaying == P_BBC)
			{
				fillBBCSwing(swingbuf == 2 ? 1 : 2);
				nextbuf = swingbuf;
			}
		}
	}
	if (wav_filesize <= 0 && (CurrentlyPlaying == P_WAV || (CurrentlyPlaying == P_FLAC) || (CurrentlyPlaying == P_MP3) || (CurrentlyPlaying == P_MIDI)))
	{
		if (trackplaying == trackstoplay)
		{
			playreadcomplete = 1;
		}
		else
		{
			if (CurrentlyPlaying == P_MIDI && AUDIO_USES_VS1053 && VSbuffer > 32)
				return;
			PlayAlbumTrack(trackplaying + 1);
		}
	}
}
/******************************************************************************************
 * Keep audio playing through a long C loop inside one statement
 *
 * routinechecks() refills the swing buffers between statements, so a statement that runs
 * for a long time (the image decoders behind LOAD BMP/JPG/PNG, SPRITE/BLIT LOADBMP and
 * SPRITE LOADPNG) leaves the IRQ replaying the last buffer until it ends.  Those loops call
 * this instead: the audio part of routinechecks() and the Bluetooth poll that feeds a BT
 * speaker, without the cursor refresh, USB and touch work that does not belong in the
 * middle of a draw.  Nothing is done while a flash write has interrupts off (FLASH LOAD
 * IMAGE): the output is stopped then anyway and the card must not be touched.
 *******************************************************************************************/
void CheckAudio(void)
{
	if (irqs_off_pico)
		return;
	if (CurrentlyPlaying == P_WAV || CurrentlyPlaying == P_FLAC ||
		CurrentlyPlaying == P_MP3 || CurrentlyPlaying == P_MIDI)
	{
#if defined(PICOMITE) || defined(PICOMITEMIN)
		if (SPIatRisk)
			mutex_enter_blocking(&frameBufferMutex);
		checkWAVinput();
		if (SPIatRisk)
			mutex_exit(&frameBufferMutex);
#else
		checkWAVinput();
#endif
	}
	else if (CurrentlyPlaying == P_MOD || CurrentlyPlaying == P_ARRAY ||
			 CurrentlyPlaying == P_SOUND || CurrentlyPlaying == P_TONE || CurrentlyPlaying == P_BBC
#ifdef rp2350
			 || CurrentlyPlaying == P_SAMPLE
#endif
	)
	{
		checkWAVinput();
	}
	ProcessBT();
}
void audio_checks(void)
{
	if (playreadcomplete == 1)
	{
		if (!(bcount[1] || bcount[2]))
		{
			if (AUDIO_USES_VS1053 && VSbuffer > 32)
				return;
			int wasPlaying = CurrentlyPlaying; // save before StopAudio changes it
			if (CurrentlyPlaying == P_FLAC)
				drflac_close(myflac);
			if (CurrentlyPlaying == P_MOD)
				FreeMemorySafe((void **)&mcontext); // CloseAudio frees it again otherwise
			if (CurrentlyPlaying == P_WAV)
				FreeMemorySafe((void **)&mywav);
#ifdef rp2350
			if (CurrentlyPlaying == P_MP3 && !AUDIO_USES_VS1053)
			{
				drmp3_uninit(mymp3);
				FreeMemorySafe((void **)&mymp3);
			}
#endif
			FreeMemorySafe((void **)&sbuff1);
			FreeMemorySafe((void **)&sbuff2);
			FreeMemorySafe((void **)&alist);
			if (AUDIO_USES_VS1053)
			{
				pwm_set_irq0_enabled(AUDIO_SLICE, false);
				CurrentlyPlaying = P_NOTHING;
			}
			else
				StopAudio();
			if (wasPlaying < P_APP && wasPlaying != P_ARRAY && wasPlaying != P_SAMPLE && wasPlaying != P_TONE && wasPlaying != P_SOUND && wasPlaying != P_BBC && WAV_fnbr)
				FileClose(WAV_fnbr);
			WAVcomplete = true;
			if (WAVInterrupt != NULL) IntSignal();
		}
	}
}
/*  @endcond */
