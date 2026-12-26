/* endian.h: picopltf.h includes it, and newlib has none. The RP2350 runs little-endian. */
#ifndef TTS_ENDIAN_H
#define TTS_ENDIAN_H
#define __LITTLE_ENDIAN 1234
#define __BIG_ENDIAN 4321
#define __BYTE_ORDER __LITTLE_ENDIAN
#endif
