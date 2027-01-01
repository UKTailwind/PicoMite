/***********************************************************************************************************************
USBBluetooth.c - a USB Bluetooth dongle, for the builds with a USB host and the Bluetooth host (USBBLUETOOTH): a TinyUSB
application class driver (usbh_app_driver_get_cb, with USBXInput.c's) for the Bluetooth class's primary controller (class
0xE0, subclass 0x01, protocol 0x01). The transport is the Bluetooth Core Specification's, Volume 4 Part B: HCI commands as
class requests on endpoint 0, events on an interrupt IN endpoint, ACL data on a bulk IN and a bulk OUT. The SCO interface
(isochronous, for telephone sound) is left unclaimed. BTController.c gives it to BTstack.

Any dongle that keeps to the specification should do (CSR8510: nothing is loaded). A Realtek RTL8761B's (TP-Link UB500,
2357:0604) runs from a small ROM until it has been given its firmware, which it loses at each restart of the board: the two
files of linux-firmware's rtl_bt, in A:/btfw (rtl8761bu_fw.bin and rtl8761bu_config.bin), loaded in 0.15 s.

TinyUSB's callbacks only note what has happened, and ask for the next packet; BTstack is told by usbbt_poll(), from
btc_poll() on the main thread.
***********************************************************************************************************************/
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "tusb.h"
#include "host/usbh_pvt.h"
#include "bluetooth/BTController.h"

static struct
{
    uint8_t daddr; // 0: none
    uint8_t itf_num, ep_evt, ep_in, ep_out;
    uint16_t evt_size;
} bt;

CFG_TUSB_MEM_ALIGN static uint8_t evt_pkt[16];
static uint8_t evt[258]; // an event put together from its packets
static uint16_t evt_len;
static bool evt_ready; // evt holds one whole: the endpoint is not read again until evt_next()
static bool configured, linked;
#define acl_in (btc_rx + BTC_RX_PRE)
static uint16_t acl_len;
static bool acl_ready;          // acl_in holds one whole packet: not read again until acl_next()
static bool cmd_busy, acl_busy; // BTstack's packet is being sent
static bool cmd_sent, acl_sent; // it has gone, and BTstack has not been told
static bool acl_lost;           // the dongle has not had it
static uint8_t acl_handle[2];   // the connection it is for
static uint8_t *cmd_packet;
static int cmd_size; // a command waiting for usbbt_poll()
static uint32_t errors, acl_us; // acl_us: when the last packet's sending began

static void evt_listen(void)
{
    if (!bt.daddr || !usbh_edpt_claim(bt.daddr, bt.ep_evt))
        return;
    if (!usbh_edpt_xfer(bt.daddr, bt.ep_evt, evt_pkt, bt.evt_size))
        usbh_edpt_release(bt.daddr, bt.ep_evt);
}

static void evt_next(void)
{
    evt_len = 0;
    evt_ready = false;
    evt_listen();
}

static void acl_listen(void) // the next of a packet: 64 bytes, then what its header says is still to come
{
    uint16_t want = 64;
    if (!bt.daddr || !linked || !usbh_edpt_claim(bt.daddr, bt.ep_in))
        return;
    if (acl_len >= 4)
        want = (4 + (acl_in[2] | acl_in[3] << 8) - acl_len + 63) & ~63;
    if (!usbh_edpt_xfer(bt.daddr, bt.ep_in, acl_in + acl_len, want))
        usbh_edpt_release(bt.daddr, bt.ep_in);
}

static void acl_next(void)
{
    acl_len = 0;
    acl_ready = false;
    acl_listen();
}

bool usbbt_init(void)
{
    memset(&bt, 0, sizeof(bt));
    return true;
}

bool usbbt_deinit(void)
{
    return true;
}

uint16_t usbbt_open(uint8_t rhport, uint8_t daddr, const tusb_desc_interface_t *itf, uint16_t max_len)
{
    (void)rhport;
    if (itf->bInterfaceClass != 0xE0 || itf->bInterfaceSubClass != 0x01 || itf->bInterfaceProtocol != 0x01)
        return 0;
    if (bt.daddr || itf->bAlternateSetting != 0)
        return 0; // one dongle; and its SCO interface, which has the same class
    uint16_t len = tu_desc_len(itf);
    const uint8_t *p = tu_desc_next(itf);
    const tusb_desc_endpoint_t *e_evt = NULL, *e_in = NULL, *e_out = NULL;
    while (len < max_len && tu_desc_len(p) && tu_desc_type(p) != TUSB_DESC_INTERFACE)
    {
        if (tu_desc_type(p) == TUSB_DESC_ENDPOINT)
        {
            const tusb_desc_endpoint_t *ep = (const tusb_desc_endpoint_t *)p;
            bool in = tu_edpt_dir(ep->bEndpointAddress) == TUSB_DIR_IN;
            if (ep->bmAttributes.xfer == TUSB_XFER_INTERRUPT && in)
                e_evt = ep;
            else if (ep->bmAttributes.xfer == TUSB_XFER_BULK && in)
                e_in = ep;
            else if (ep->bmAttributes.xfer == TUSB_XFER_BULK)
                e_out = ep;
        }
        len += tu_desc_len(p);
        p = tu_desc_next(p);
    }
    if (!e_evt || !e_in || !e_out || tu_edpt_packet_size(e_evt) > sizeof(evt_pkt))
        return 0;
    bt.itf_num = itf->bInterfaceNumber;
    bt.ep_evt = e_evt->bEndpointAddress;
    bt.evt_size = tu_edpt_packet_size(e_evt);
    bt.ep_in = e_in->bEndpointAddress;
    bt.ep_out = e_out->bEndpointAddress;
    if (!tuh_edpt_open(daddr, e_evt) || !tuh_edpt_open(daddr, e_in) || !tuh_edpt_open(daddr, e_out))
        return 0; // (no endpoint free: usbh.c reports it, EP_FULL)
    bt.daddr = daddr;
    return len;
}

bool usbbt_set_config(uint8_t daddr, uint8_t itf_num)
{
    if (bt.daddr == daddr && bt.itf_num == itf_num)
    {
        linked = cmd_busy = acl_busy = cmd_sent = acl_sent = acl_ready = false;
        cmd_size = acl_len = 0;
        evt_next();
        configured = true;
    }
    usbh_driver_set_config_complete(daddr, itf_num);
    return true;
}

// a transfer of the dongle's has ended
static void took(uint8_t ep_addr, xfer_result_t result, uint32_t n)
{
    if (ep_addr == bt.ep_out)
    {
        if (result != XFER_RESULT_SUCCESS)
            errors++, acl_lost = true;
        acl_sent = true;
        return;
    }
    if (ep_addr == bt.ep_in)
    {
        if (result != XFER_RESULT_SUCCESS)
            errors++;
        else if (n)
        {
            acl_len += n;
            if (acl_len >= 4)
            {
                uint32_t whole = 4 + (acl_in[2] | acl_in[3] << 8);
                if (whole > BTC_RX_MAX || acl_len > whole)
                    acl_len = 0, errors++;
                else if (acl_len == whole)
                    acl_ready = true;
            }
            else
                acl_len = 0, errors++;
        }
        if (!acl_ready)
            acl_listen();
        return;
    }
    if (result != XFER_RESULT_SUCCESS)
        errors++;
    else if (n)
    {
        if (evt_len + n > sizeof(evt))
            evt_len = 0, errors++;
        memcpy(evt + evt_len, evt_pkt, n);
        evt_len += n;
        if (evt_len >= 2 && evt_len >= 2u + evt[1])
            evt_ready = true;
    }
    if (!evt_ready)
        evt_listen();
}

bool usbbt_xfer_cb(uint8_t daddr, uint8_t ep_addr, xfer_result_t result, uint32_t n)
{
    if (daddr != bt.daddr)
        return false;
    took(ep_addr, result, n);
    return true;
}

void usbbt_close(uint8_t daddr)
{
    if (daddr != bt.daddr)
        return;
    memset(&bt, 0, sizeof(bt));
    configured = false;
}

/* tuh_task(), not from inside itself: a callback of it that prints can reach ProcessBT() */
void USBTask(void)
{
    static bool in_task;
    if (in_task)
        return;
    in_task = true;
    tuh_task();
    in_task = false;
#ifdef USBWIFI_DUAL
    extern void usbwifi_service(void); /* (net/USBWiFi.c: the USB Wi-Fi adapter looked for again, 5 s after the start) */
    usbwifi_service();
#endif
}

/* ---- before BTstack has it ---- */
static void say(const char *fmt, ...)
{
    char line[120];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    MMPrintString(line);
}

static bool evt_wait(uint32_t ms) // an event within ms (the caller calls evt_next() when it has done with it)
{
    uint32_t t0 = time_us_32();
    while (!evt_ready && bt.daddr)
    {
        if (time_us_32() - t0 > ms * 1000)
            return false;
        USBTask();
    }
    return evt_ready;
}

/* A command, and its Command Complete (or Command Status, for the ones that have only that) waited for. The return
   parameters (a Command Complete's, the status first) are copied to ret. The status, or -1 not sent, -2 no answer. */
static int hci(uint16_t opcode, const uint8_t *par, uint8_t n, uint8_t *ret, int max)
{
    CFG_TUSB_MEM_ALIGN uint8_t cmd[258];
    cmd[0] = (uint8_t)opcode;
    cmd[1] = opcode >> 8;
    cmd[2] = n;
    if (n)
        memcpy(cmd + 3, par, n);
    const tusb_control_request_t req = {
        .bmRequestType = 0x20, // host to device, class, device
        .bRequest = 0, .wValue = 0, .wIndex = 0, .wLength = 3u + n};
    xfer_result_t result = XFER_RESULT_INVALID;
    tuh_xfer_t x = {.daddr = bt.daddr, .ep_addr = 0, .setup = &req, .buffer = cmd, .complete_cb = NULL,
                    .user_data = (uintptr_t)&result};
    if (!tuh_control_xfer(&x) || result != XFER_RESULT_SUCCESS)
        return -1;
    while (evt_wait(2000))
    {
        int status = -3;
        if (evt[0] == 0x0E && evt_len >= 6 && (evt[3] | evt[4] << 8) == opcode)
        {
            status = evt[5];
            if (ret)
                memcpy(ret, evt + 5, MIN(max, evt_len - 5));
        }
        else if (evt[0] == 0x0F && evt_len >= 6 && (evt[4] | evt[5] << 8) == opcode)
            status = evt[2];
        evt_next();
        if (status != -3)
            return status;
    }
    return -2;
}

static uint32_t le32(const uint8_t *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static int lfs_at(int fnbr, uint32_t pos, uint8_t *b, int n) // n bytes of an open A: file from pos
{
    if (lfs_file_seek(&lfs, FileTable[fnbr].lfsptr, pos, LFS_SEEK_SET) < 0)
        return -1;
    return lfs_file_read(&lfs, FileTable[fnbr].lfsptr, b, n);
}

/* Realtek's firmware (linux-firmware's rtl_bt, as Linux's btrtl.c and BTstack's btstack_chipset_realtek.c load it). The
   file: "Realtech", the version (4 bytes), the number of patches n (2), then n chip ids (2 each), n lengths (2 each)
   and n offsets (4 each); 51 04 FD 77 at its end. The patch for chip id ROM version + 1 goes to the chip 252 bytes a
   command (0xFC20: an index first, bit 7 set on the last), its last 4 bytes replaced by the version, and the config
   file's bytes after it. Read from the file as it goes: nothing is held but one command. */
static bool realtek_load(uint8_t rom)
{
    static const char fw[] = "A:/btfw/rtl8761bu_fw.bin", cfg[] = "A:/btfw/rtl8761bu_config.bin";
    uint8_t b[253], config[16];
    int ncfg = 0, f;
    if (!ExistsFile((char *)fw))
    {
        say("USB Bluetooth dongle not used: it needs %s\r\n> ", fw);
        return false;
    }
    if (ExistsFile((char *)cfg))
    {
        f = FindFreeFileNbr();
        if (BasicFileOpen((char *)cfg, f, FA_READ))
        {
            ncfg = lfs_at(f, 0, config, sizeof(config));
            ForceFileClose(f);
        }
        if (ncfg < 0)
            ncfg = 0;
    }
    f = FindFreeFileNbr();
    if (!BasicFileOpen((char *)fw, f, FA_READ))
        return false;
    uint32_t len = 0, off = 0, size = lfs_file_size(&lfs, FileTable[f].lfsptr), version = 0;
    if (lfs_at(f, size - 4, b, 4) == 4 && memcmp(b, "\x51\x04\xFD\x77", 4) == 0 && lfs_at(f, 0, b, 128) == 128 &&
        memcmp(b, "Realtech", 8) == 0)
    {
        int n = b[12] | b[13] << 8;
        version = le32(b + 8);
        for (int i = 0; i < n && 14 + 8 * n <= 128; i++)
            if ((b[14 + 2 * i] | b[15 + 2 * i] << 8) == rom + 1)
            {
                len = b[14 + 2 * n + 2 * i] | b[15 + 2 * n + 2 * i] << 8;
                off = le32(b + 14 + 4 * n + 4 * i);
            }
    }
    if (len < 4 || off + len > size)
    {
        ForceFileClose(f);
        say("USB Bluetooth dongle not used: %s is not for it (ROM %d)\r\n> ", fw, rom);
        return false;
    }
    uint32_t total = len + ncfg, pos = 0;
    int r = 0, index = 0;
    while (pos < total && r == 0)
    {
        int n = MIN(252, total - pos);
        for (int k = 0; k < n;)
        {
            uint32_t at = pos + k;
            if (at < len - 4)
            {
                int m = MIN((uint32_t)(n - k), len - 4 - at);
                if (lfs_at(f, off + at, b + 1 + k, m) != m)
                {
                    r = -4;
                    break;
                }
                k += m;
            }
            else
            {
                b[1 + k] = at < len ? (uint8_t)(version >> (8 * (at - (len - 4)))) : config[at - len];
                k++;
            }
        }
        b[0] = index | (pos + n == total ? 0x80 : 0);
        if (++index > 0x7F)
            index = 1;
        if (r == 0)
            r = hci(0xFC20, b, n + 1, NULL, 0);
        pos += n;
    }
    ForceFileClose(f);
    if (r)
        say("USB Bluetooth dongle not used: its firmware was not taken (%d)\r\n> ", r);
    return r == 0;
}

bool usbbt_prepare(void)
{
    uint8_t v[9] = {0}, rom[2] = {0};
    int r = hci(0x0C03, NULL, 0, NULL, 0); // HCI_Reset
    if (r == 0)
        r = hci(0x1001, NULL, 0, v, 9); // Read_Local_Version
    if (r)
    {
        if (bt.daddr)
            say("USB Bluetooth dongle not used: it does not answer (%d)\r\n> ", r);
        return false;
    }
    if ((v[5] | v[6] << 8) == 93 && (v[7] | v[8] << 8) == 0x8761) // Realtek's, and its ROM's own version: no firmware in it
        return hci(0xFC6D, NULL, 0, rom, 2) == 0 && realtek_load(rom[1]) && hci(0x0C03, NULL, 0, NULL, 0) == 0;
    return true;
}

/* ---- BTstack's ---- */
bool usbbt_here(void)
{
    return configured;
}

uint32_t usbbt_errors(void)
{
    return errors;
}

void usbbt_link(bool on)
{
    linked = on;
    if (on)
    {
        cmd_busy = acl_busy = cmd_sent = acl_sent = false;
        cmd_size = 0;
        if (!acl_ready)
            acl_len = 0;
        acl_next();
    }
}

bool usbbt_can_send(uint8_t type)
{
    return bt.daddr && linked && !(type == BTC_CMD ? cmd_busy : acl_busy);
}

bool usbbt_sending(void) // (btc_poll waits for it, but not for one that the dongle does not take: under a millisecond else)
{
    return bt.daddr && acl_busy && time_us_32() - acl_us < 20000;
}

int usbbt_send(uint8_t type, uint8_t *packet, int size)
{
    if (!bt.daddr)
        return -1;
    if (type == BTC_CMD)
    { // (from usbbt_poll(): a control transfer may have to wait for another device's)
        cmd_busy = true;
        cmd_packet = packet;
        cmd_size = size;
        return 0;
    }
    if (type != BTC_ACL)
        return -1;
    acl_busy = true;
    acl_lost = false;
    acl_handle[0] = packet[0], acl_handle[1] = packet[1] & 0x0F;
    acl_us = time_us_32();
    if (!usbh_edpt_claim(bt.daddr, bt.ep_out))
        errors++, acl_sent = acl_lost = true;
    else if (!usbh_edpt_xfer(bt.daddr, bt.ep_out, packet, size))
        usbh_edpt_release(bt.daddr, bt.ep_out), errors++, acl_sent = acl_lost = true;
    return 0;
}

static void cmd_done(tuh_xfer_t *x)
{
    if (x->result != XFER_RESULT_SUCCESS)
        errors++;
    cmd_sent = true;
}

bool usbbt_poll(btc_handler to_stack)
{
    static uint8_t sent[2] = {BTC_EVT_SENT, 0};
    bool any = false;
    USBTask();
    if (cmd_size && bt.daddr)
    {
        const tusb_control_request_t req = {
            .bmRequestType = 0x20, .bRequest = 0, .wValue = 0, .wIndex = 0, .wLength = cmd_size};
        tuh_xfer_t x = {.daddr = bt.daddr, .ep_addr = 0, .setup = &req, .buffer = cmd_packet, .complete_cb = cmd_done};
        cmd_size = 0;
        if (!tuh_control_xfer(&x))
            errors++, cmd_sent = true; // (BTstack's own timeouts ask again)
    }
    if (bt.daddr && acl_busy && !acl_sent && time_us_32() - acl_us > 1000000)
    { // the dongle does not take it: given up, or nothing more would go to it until it was plugged in again
        tuh_edpt_abort_xfer(bt.daddr, bt.ep_out);
        errors++, acl_sent = acl_lost = true;
    }
    if (cmd_sent)
        cmd_sent = cmd_busy = false, any = true, to_stack(BTC_EVT, sent, 2);
    if (acl_sent)
    {
        if (acl_lost)
        { // the dongle will never report it as completed, and BTstack sends nothing more once it waits for three
            uint8_t gone[7] = {0x13 /* HCI_EVENT_NUMBER_OF_COMPLETED_PACKETS */, 5, 1, acl_handle[0], acl_handle[1], 1, 0};
            acl_lost = false;
            to_stack(BTC_EVT, gone, 7);
        }
        acl_sent = acl_busy = false, any = true, to_stack(BTC_EVT, sent, 2);
    }
    if (evt_ready)
        any = true, to_stack(BTC_EVT, evt, evt_len), evt_next();
    if (acl_ready)
        any = true, to_stack(BTC_ACL, acl_in, acl_len), acl_next();
    return any;
}
