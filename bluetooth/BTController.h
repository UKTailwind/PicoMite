/* BTController.h - the Bluetooth radio BTstack runs on, in the builds with both a USB host and the Bluetooth host
   (USBBLUETOOTH: the PC3 and HDMIBTH): a USB dongle if one is plugged in, else the CYW43's own (BTController.c). */
#ifndef BTCONTROLLER_H
#define BTCONTROLLER_H
#include <stdbool.h>
#include <stdint.h>

enum { BTC_NONE, BTC_CHIP, BTC_DONGLE };
extern volatile int BTController; /* the one in use */

void btc_chip_ready(void);  /* at boot: the CYW43 answered, and its Bluetooth may be used (OPTION RADIO) */
void btc_service(void);     /* the main loop's: starts one, and changes over as a dongle comes and goes */
void btc_poll(void);        /* ProcessBT()'s, at most once a millisecond */
bool btc_available(void);   /* BLUETOOTH commands may be used: the CYW43's half is on, or a dongle is running */
bool btc_radio_up(void);    /* the CYW43 is initialised: cyw43_arch_poll() and cyw43_ioctl() may be called */
const char *btc_name(void); /* for BLUETOOTH STATUS */
void btc_lock(void);        /* the main thread in BTstack itself (a BLUETOOTH command): btc_poll() leaves it alone */
void btc_unlock(void);

/* input/USBBluetooth.c: the dongle */
typedef void (*btc_handler)(uint8_t type, uint8_t *packet, uint16_t size); /* BTstack's, for what comes in */
#define BTC_CMD 1 /* BTstack's packet types: HCI_COMMAND_DATA_PACKET, HCI_ACL_DATA_PACKET, HCI_EVENT_PACKET */
#define BTC_ACL 2
#define BTC_EVT 4
#define BTC_EVT_SENT 0x6E /* HCI_EVENT_TRANSPORT_PACKET_SENT */
#define BTC_RX_PRE 16     /* room BTstack (and the CYW43's packet header) may use before a packet */
#define BTC_RX_MAX 1088   /* an ACL packet, to a whole number of 64-byte USB packets */
extern uint8_t btc_rx[BTC_RX_PRE + BTC_RX_MAX]; /* the packet coming in: one radio is in use at a time, so they share it */
bool usbbt_here(void);    /* a dongle is plugged in */
bool usbbt_prepare(void); /* it is reset, and a Realtek one given its firmware: true if it can be used */
void usbbt_link(bool on); /* ACL data is read for BTstack, or not */
bool usbbt_can_send(uint8_t type);
int usbbt_send(uint8_t type, uint8_t *packet, int size);
bool usbbt_poll(btc_handler to_stack); /* TinyUSB's work, and what is done told to BTstack: true if there was something */
bool usbbt_sending(void);              /* a sound (ACL) packet is on its way to the dongle */
uint32_t usbbt_errors(void);
void USBTask(void);                    /* tuh_task(), but not from inside itself */
#endif
