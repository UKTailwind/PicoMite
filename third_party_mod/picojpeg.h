/* 
 * @cond
 * The following section will be excluded from the documentation.
 */
//------------------------------------------------------------------------------
// picojpeg - Public domain, Rich Geldreich <richgel99@gmail.com>
//------------------------------------------------------------------------------
#ifndef PICOJPEG_H
#define PICOJPEG_H

#ifdef __cplusplus
extern "C" {
#endif
#include "stdint.h"
// Error codes
enum
{
   PJPG_NO_MORE_BLOCKS = 1,
   PJPG_BAD_DHT_COUNTS,
   PJPG_BAD_DHT_INDEX,
   PJPG_BAD_DHT_MARKER,
   PJPG_BAD_DQT_MARKER,
   PJPG_BAD_DQT_TABLE,
   PJPG_BAD_PRECISION,
   PJPG_BAD_HEIGHT,
   PJPG_BAD_WIDTH,
   PJPG_TOO_MANY_COMPONENTS,
   PJPG_BAD_SOF_LENGTH,
   PJPG_BAD_VARIABLE_MARKER,
   PJPG_BAD_DRI_LENGTH,
   PJPG_BAD_SOS_LENGTH,
   PJPG_BAD_SOS_COMP_ID,
   PJPG_W_EXTRA_BYTES_BEFORE_MARKER,
   PJPG_NO_ARITHMITIC_SUPPORT,
   PJPG_UNEXPECTED_MARKER,
   PJPG_NOT_JPEG,
   PJPG_UNSUPPORTED_MARKER,
   PJPG_BAD_DQT_LENGTH,
   PJPG_TOO_MANY_BLOCKS,
   PJPG_UNDEFINED_QUANT_TABLE,
   PJPG_UNDEFINED_HUFF_TABLE,
   PJPG_NOT_SINGLE_SCAN,
   PJPG_UNSUPPORTED_COLORSPACE,
   PJPG_UNSUPPORTED_SAMP_FACTORS,
   PJPG_DECODE_ERROR,
   PJPG_BAD_RESTART_MARKER,
   PJPG_ASSERTION_ERROR,
   PJPG_BAD_SOS_SPECTRAL,
   PJPG_BAD_SOS_SUCCESSIVE,
   PJPG_STREAM_READ_ERROR,
   PJPG_NOTENOUGHMEM,
   PJPG_UNSUPPORTED_COMP_IDENT,
   PJPG_UNSUPPORTED_QUANT_TABLE,
   PJPG_UNSUPPORTED_MODE,       // picojpeg doesn't support progressive JPEG's
};  

// Scan types
typedef enum
{
   PJPG_GRAYSCALE,
   PJPG_YH1V1,
   PJPG_YH2V1,
   PJPG_YH1V2,
   PJPG_YH2V2
} pjpeg_scan_type_t;

typedef struct
{
   // Image resolution
   int m_width;
   int m_height;
   
   // Number of components (1 or 3)
   int m_comps;
   
   // Total number of minimum coded units (MCU's) per row/col.
   int m_MCUSPerRow;
   int m_MCUSPerCol;
   
   // Scan type
   pjpeg_scan_type_t m_scanType;
   
   // MCU width/height in pixels (each is either 8 or 16 depending on the scan type)
   int m_MCUWidth;
   int m_MCUHeight;

   // m_pMCUBufR, m_pMCUBufG, and m_pMCUBufB are pointers to internal MCU Y or RGB pixel component buffers.
   // Each time pjpegDecodeMCU() is called successfully these buffers will be filled with 8x8 pixel blocks of Y or RGB pixels.
   // Each MCU consists of (m_MCUWidth/8)*(m_MCUHeight/8) Y/RGB blocks: 1 for greyscale/no subsampling, 2 for H1V2/H2V1, or 4 blocks for H2V2 sampling factors. 
   // Each block is a contiguous array of 64 (8x8) bytes of a single component: either Y for grayscale images, or R, G or B components for color images.
   //
   // The 8x8 pixel blocks are organized in these byte arrays like this:
   //
   // PJPG_GRAYSCALE: Each MCU is decoded to a single block of 8x8 grayscale pixels. 
   // Only the values in m_pMCUBufR are valid. Each 8 bytes is a row of pixels (raster order: left to right, top to bottom) from the 8x8 block.
   //
   // PJPG_H1V1: Each MCU contains is decoded to a single block of 8x8 RGB pixels.
   //
   // PJPG_YH2V1: Each MCU is decoded to 2 blocks, or 16x8 pixels.
   // The 2 RGB blocks are at byte offsets: 0, 64
   //
   // PJPG_YH1V2: Each MCU is decoded to 2 blocks, or 8x16 pixels. 
   // The 2 RGB blocks are at byte offsets: 0, 
   //                                       128
   //
   // PJPG_YH2V2: Each MCU is decoded to 4 blocks, or 16x16 pixels.
   // The 2x2 block array is organized at byte offsets:   0,  64, 
   //                                                   128, 192
   //
   // It is up to the caller to copy or blit these pixels from these buffers into the destination bitmap.
   unsigned char *m_pMCUBufR;
   unsigned char *m_pMCUBufG;
   unsigned char *m_pMCUBufB;

#ifdef rp2350
   // MMBasic: 1 for a progressive JPEG (SOF2), which pjpeg_decode_init decodes whole into its coefficient store
   int m_progressive;
#endif
} pjpeg_image_info_t;

typedef unsigned char (*pjpeg_need_bytes_callback_t)(unsigned char* pBuf, unsigned char buf_size, unsigned char *pBytes_actually_read, void *pCallback_data);

#ifdef rp2350
// MMBasic (the RP2350 builds): progressive JPEGs (SOF2). Every scan is read by pjpeg_decode_init into a store of the image's DCT
// coefficients, 2 bytes each (3 bytes a pixel for 4:2:0, 4 for 4:2:2, 6 for 4:4:4, 2 for grey), asked for through
// pjpeg_alloc, which the caller sets before pjpeg_decode_init and frees after (NULL: a progressive file is refused,
// PJPG_UNSUPPORTED_MODE, as before; no room: PJPG_NOTENOUGHMEM). pjpeg_decode_mcu then makes each MCU from the store
// through the same dequantising, IDCT and colour conversion as a baseline file's: a progressive file made from a
// baseline one without loss (jpegtran -progressive) decodes to exactly the same pixels.
typedef void *(*pjpeg_alloc_t)(unsigned long size, void *pCallback_data);
extern pjpeg_alloc_t pjpeg_alloc;
#endif

// Initializes the decompressor. Returns 0 on success, or one of the above error codes on failure.
// pNeed_bytes_callback will be called to fill the decompressor's internal input buffer.
// If reduce is 1, only the first pixel of each block will be decoded. This mode is much faster because it skips the AC dequantization, IDCT and chroma upsampling of every image pixel.
// Not thread safe.
unsigned char pjpeg_decode_init(pjpeg_image_info_t *pInfo, pjpeg_need_bytes_callback_t pNeed_bytes_callback, void *pCallback_data, unsigned char reduce);

// Decompresses the file's next MCU. Returns 0 on success, PJPG_NO_MORE_BLOCKS if no more blocks are available, or an error code.
// Must be called a total of m_MCUSPerRow*m_MCUSPerCol times to completely decompress the image.
// Not thread safe.
unsigned char pjpeg_decode_mcu(void);
// 128 bytes
extern int16_t *gCoeffBuf;

// 8*8*4 bytes * 3 = 768
extern uint8_t *gMCUBufR;
extern uint8_t *gMCUBufG;
extern uint8_t *gMCUBufB;

// 256 bytes
extern int16_t *gQuant0;
extern int16_t *gQuant1;
extern uint8_t *gHuffVal2;
extern uint8_t *gHuffVal3;
extern uint8_t *gInBuf;
#define PJPG_MAX_IN_BUF_SIZE 256

#ifdef __cplusplus
}
#endif

#endif // PICOJPEG_H
/*  @endcond */
