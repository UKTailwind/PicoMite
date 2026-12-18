/* TinyUSB's settings for the USB Wi-Fi adapter (usbwifi/dongle): a full-speed CDC-NCM device */
#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

#define CFG_TUSB_RHPORT0_MODE OPT_MODE_DEVICE
#define CFG_TUD_ENABLED 1
#ifndef BOARD_TUD_RHPORT
#define BOARD_TUD_RHPORT 0
#endif
#define CFG_TUD_MAX_SPEED OPT_MODE_FULL_SPEED
#define CFG_TUD_ENDPOINT0_SIZE 64

#define CFG_TUD_NCM 1
#define CFG_TUD_ECM_RNDIS 0
/* An NTB holds one full frame (1514 bytes) and its headers, or several small ones: the host keeps one 2 KB buffer
   each way (its RAM is tight). Eight to the host here: a TCP window's burst (23 KB, 16 frames, packed two or more to an
   NTB) waits here while the host takes them one at a time, where two dropped frames and TCP slowed down (18 Dec 2026). */
#define CFG_TUD_NCM_IN_NTB_MAX_SIZE 2048
#define CFG_TUD_NCM_OUT_NTB_MAX_SIZE 2048
#define CFG_TUD_NCM_IN_NTB_N 8
#define CFG_TUD_NCM_OUT_NTB_N 2

#endif
