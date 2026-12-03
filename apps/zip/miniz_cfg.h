/* miniz_cfg.h: miniz's settings for the PicoMite's archive programs (apps/zip), given to every source (-include).
   MIT License, as pmimg.h.
   - No stdio: the programs give miniz their own reading and writing (the SDK's POSIX calls), and its file helpers
     would want utime(), which the firmware has not.
   - The Cortex-M33: little-endian, 32-bit registers; unaligned words are left to memcpy (its LDRD and LDM fault on
     them). */
#define MINIZ_RELEASE "3.1.2"           /* (make.py's: the help says it; miniz's own MZ_VERSION is 11.3.2) */
#define MINIZ_NO_STDIO
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#define MINIZ_LITTLE_ENDIAN 1
#define MINIZ_HAS_64BIT_REGISTERS 0
#define MINIZ_USE_UNALIGNED_LOADS_AND_STORES 0
