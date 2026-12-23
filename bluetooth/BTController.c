/***********************************************************************************************************************
BTController.c - which Bluetooth radio BTstack runs on, in the builds with a USB host and the Bluetooth host (USBBLUETOOTH:
the PC3 and HDMIBTH).

- A USB dongle (input/USBBluetooth.c) is used if one is plugged in. The CYW43 is then the WiFi's alone, and both have the
  air to themselves: one CYW43 cannot play a station from the WiFi to a Bluetooth speaker (docs/Internet_Radio_Study.md),
  with a dongle it does. It needs no OPTION: OPTION RADIO WEB or NONE does not turn it off.
- Else the CYW43's own Bluetooth, as OPTION RADIO says (the HDMIBTH has no such option: always).
- The choice is made BOOT_WAIT_MS after the start, when the USB devices have been found, and again when a dongle is plugged
  in or pulled out. A pairing is with the radio it was made on (a device knows us by its address), so each has its own,
  kept apart in the bond store: a speaker or keyboard is paired once with each, and found again by whichever is in use.

The SDK starts BTstack from cyw43_arch_init() (btstack_cyw43_init), on the CYW43 and on the CYW43's async context. Here the
linker's --wrap gives that call to this file, which sets BTstack up once for either radio, so that
- its transport is this file's, which passes the packets to the radio in use. The CYW43's side is pico-sdk's
  btstack_hci_transport_cyw43.c (BSD-3-Clause, Copyright (c) 2023 Raspberry Pi (Trading) Ltd.), and its run loop is
  pico-sdk's btstack_run_loop_async_context.c (the same), made a polled one as the CMM2's is;
- nothing runs but from btc_poll(), on the main thread. Not from an interrupt: the HDMI output was unstable when the sound
  was sent from one (17 December 2026), as it had been before with the SDK's background context.
***********************************************************************************************************************/
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "pico/async_context.h"
#include "pico/cyw43_arch.h"
#include "pico/btstack_chipset_cyw43.h"
#include "cyw43.h"
#include "btstack.h"
#include "btstack_tlv_flash_bank.h"
#include "classic/btstack_link_key_db_tlv.h"
#include "ble/le_device_db_tlv.h"
#include "BTController.h"
#include "BTKeyboard.h"
#include "BTAudio.h"

#define BOOT_WAIT_MS 4500 /* the USB host starts at 2 s; a hub and what is on it take a second or two more */

volatile int BTController = BTC_NONE;
__attribute__((aligned(4))) uint8_t btc_rx[BTC_RX_PRE + BTC_RX_MAX];
_Static_assert(BTC_RX_PRE >= HCI_INCOMING_PRE_BUFFER_SIZE, "btc_rx: BTstack wants more before a packet");
_Static_assert(BTC_RX_MAX >= HCI_INCOMING_PACKET_BUFFER_SIZE, "btc_rx: BTstack's packets are longer");

static bool arch_up;   /* cyw43_arch_init() has been done */
static bool chip_ok;   /* the CYW43 answered, and its Bluetooth half is on */
static bool stack_set; /* BTstack has been set up (its memory, run loop, transport and bond store) */
static bool stack_up;  /* ...and the Bluetooth host's services registered (bt_keyboard_init) */
static volatile int locked;
static btc_handler to_stack;

void btc_lock(void) { locked++; }
void btc_unlock(void) { locked--; }
bool btc_radio_up(void) { return arch_up; }
bool btc_available(void) { return stack_set && (chip_ok || BTController == BTC_DONGLE); }
const char *btc_name(void) { return BTController == BTC_DONGLE ? "USB dongle" : "WiFi module"; }

/* ---- the run loop: BTstack's timers and callbacks, when some is due ---- */
static volatile bool work_pending;
static bool timer_set;
static uint32_t timer_at;
static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }
static void rl_init(void)
{
    btstack_run_loop_base_init();
    work_pending = timer_set = false;
}
static void rl_set_timer(btstack_timer_source_t *ts, uint32_t timeout_in_ms)
{
    ts->timeout = now_ms() + timeout_in_ms + 1;
    work_pending = true;
}
static void rl_add_timer(btstack_timer_source_t *timer)
{
    btstack_run_loop_base_add_timer(timer);
    work_pending = true;
}
static void rl_none(void) {}
static void rl_execute_on_main_thread(btstack_context_callback_registration_t *c)
{
    btstack_run_loop_base_add_callback(c);
    work_pending = true;
}
static void rl_work(void) { work_pending = true; }
static const btstack_run_loop_t run_loop = {
    &rl_init,
    &btstack_run_loop_base_add_data_source,
    &btstack_run_loop_base_remove_data_source,
    &btstack_run_loop_base_enable_data_source_callbacks,
    &btstack_run_loop_base_disable_data_source_callbacks,
    &rl_set_timer,
    &rl_add_timer,
    &btstack_run_loop_base_remove_timer,
    &rl_none, /* (execute: not used, btc_poll does it) */
    &btstack_run_loop_base_dump_timer,
    &now_ms,
    &rl_work,
    &rl_execute_on_main_thread,
    &rl_none,
};
static bool run_loop_poll(void) /* true if there was something to do */
{
    uint32_t now = now_ms();
    if (!work_pending && !(timer_set && (int32_t)(now - timer_at) >= 0))
        return false;
    work_pending = false;
    btstack_run_loop_base_poll_data_sources();
    btstack_run_loop_base_execute_callbacks();
    btstack_run_loop_base_process_timers(now_ms());
    now = now_ms();
    int ms = btstack_run_loop_base_get_time_until_timeout(now);
    timer_set = ms != -1;
    if (timer_set)
        timer_at = now + (uint32_t)ms;
    return true;
}

/* ---- the CYW43's side ---- */
#define CHIP_HEADER 4 /* its packet header: the type is its last byte */
static btstack_data_source_t chip_source;
static bool chip_open_, chip_sent;

static void chip_read(btstack_data_source_t *ds, btstack_data_source_callback_type_t why)
{
    (void)ds, (void)why;
    uint8_t *b = btc_rx + BTC_RX_PRE - CHIP_HEADER;
    uint32_t len;
    while (chip_open_ && (len = 0, cyw43_bluetooth_hci_read(b, CHIP_HEADER + HCI_INCOMING_PACKET_BUFFER_SIZE, &len)) == 0 && len > 0)
        to_stack(b[3], b + CHIP_HEADER, len - CHIP_HEADER);
}

/* the driver's poll (cyw43_poll) has seen that the chip has Bluetooth data */
void __wrap_cyw43_bluetooth_hci_process(void)
{
    if (chip_open_)
        work_pending = true;
}

static int chip_open(void)
{
    int err = cyw43_bluetooth_hci_init(); /* (its Bluetooth firmware, the first time) */
    if (err)
        return err;
    /* the WiFi's address + 1, as pico-sdk has it */
    bd_addr_t addr;
    cyw43_hal_get_mac(0, (uint8_t *)&addr);
    addr[BD_ADDR_LEN - 1]++;
    hci_set_bd_addr(addr);
    btstack_run_loop_set_data_source_handler(&chip_source, &chip_read);
    btstack_run_loop_enable_data_source_callbacks(&chip_source, DATA_SOURCE_CALLBACK_POLL);
    btstack_run_loop_add_data_source(&chip_source);
    chip_open_ = true;
    chip_sent = false;
    return 0;
}

static void chip_close(void)
{
    btstack_run_loop_disable_data_source_callbacks(&chip_source, DATA_SOURCE_CALLBACK_POLL);
    btstack_run_loop_remove_data_source(&chip_source);
    chip_open_ = false;
}

/* ---- a dongle that has gone ----
   BTstack is switched off in its own way, which ends every link and tells the speaker's, keyboards' and serial device's
   code; it does that with commands, so they are answered here as the dongle would have: done, and the link ended. */
static bool phantom;
static uint16_t ph_opcode, ph_handle;
static bool ph_sent, ph_cmd, ph_free;
static bool phantom_poll(void)
{
    static uint8_t sent[2] = {BTC_EVT_SENT, 0};
    uint8_t e[16] = {0};
    if (ph_sent)
    {
        ph_sent = false;
        to_stack(BTC_EVT, sent, 2);
        return true;
    }
    if (ph_free)
    { /* a command the dongle never answered: the right to send another (a Command Complete of no command) */
        ph_free = false;
        e[0] = HCI_EVENT_COMMAND_COMPLETE, e[1] = 3, e[2] = 1;
        to_stack(BTC_EVT, e, 5);
        return true;
    }
    if (!ph_cmd)
        return false;
    ph_cmd = false;
    if (ph_opcode == HCI_OPCODE_HCI_DISCONNECT)
    {
        e[0] = HCI_EVENT_COMMAND_STATUS, e[1] = 4, e[3] = 1, e[4] = (uint8_t)ph_opcode, e[5] = ph_opcode >> 8;
        to_stack(BTC_EVT, e, 6);
        memset(e, 0, sizeof(e));
        e[0] = HCI_EVENT_DISCONNECTION_COMPLETE, e[1] = 4, e[3] = (uint8_t)ph_handle, e[4] = ph_handle >> 8;
        e[5] = ERROR_CODE_CONNECTION_TIMEOUT;
        to_stack(BTC_EVT, e, 6);
    }
    else
    {
        e[0] = HCI_EVENT_COMMAND_COMPLETE, e[1] = 4, e[2] = 1, e[3] = (uint8_t)ph_opcode, e[4] = ph_opcode >> 8;
        to_stack(BTC_EVT, e, 6);
    }
    return true;
}

/* ---- BTstack's transport: the radio in use ---- */
static void t_init(const void *config) { (void)config; }
static int t_open(void)
{
    if (BTController == BTC_CHIP)
        return chip_open();
    usbbt_link(true);
    return 0;
}
static int t_close(void)
{
    if (BTController == BTC_CHIP)
        chip_close();
    else
        usbbt_link(false);
    return 0;
}
static void t_register(void (*handler)(uint8_t type, uint8_t *packet, uint16_t size)) { to_stack = handler; }
static int t_can_send(uint8_t type)
{
    if (BTController == BTC_CHIP)
        return !chip_sent;
    return phantom ? !ph_sent && !ph_cmd : usbbt_can_send(type);
}
static int t_send(uint8_t type, uint8_t *packet, int size)
{
    if (BTController == BTC_CHIP)
    { /* the type goes before the packet (HCI_OUTGOING_PRE_BUFFER_SIZE); it has been copied on return */
        uint8_t *b = packet - CHIP_HEADER;
        b[3] = type;
        int err = cyw43_bluetooth_hci_write(b, size + CHIP_HEADER);
        chip_sent = err == 0;
        return err;
    }
    if (phantom)
    {
        ph_sent = true;
        if (type == BTC_CMD)
        {
            ph_cmd = true;
            ph_opcode = packet[0] | packet[1] << 8;
            ph_handle = size >= 5 ? packet[3] | packet[4] << 8 : 0;
        }
        return 0;
    }
    return usbbt_send(type, packet, size);
}
static const hci_transport_t transport = {
    .name = "PicoMite",
    .init = t_init,
    .open = t_open,
    .close = t_close,
    .register_packet_handler = t_register,
    .can_send_packet_now = t_can_send,
    .send_packet = t_send};

/* ---- the poll ----
   On the main thread. A program may come here only every 20 ms or so, and a sound packet (14 ms of sound) wants three
   things done one after another: sent, seen to have gone (under a millisecond on the USB), and BTstack told, which then
   gives the next. So it goes round until there is nothing more to do and nothing on its way out, for POLL_US at most.
   A dongle says that it has sent a packet over the air in an event of its own, and takes three at most before that; an
   event is read only while the endpoint is asked for it, so one a visit, and a program that polls every 20 ms could not
   send more than a packet a visit. So when the last visit is more than POLL_LATE_US ago and a sound packet waits for the
   dongle to take it, the visit goes on for the others (a millisecond each). */
#define POLL_US 4000
#define POLL_LATE_US 5000
void btc_poll(void)
{
    static uint8_t sent[2] = {BTC_EVT_SENT, 0};
    static bool polling;
    static uint32_t last;
    if (BTController == BTC_NONE || !stack_set || polling || locked)
        return;
    polling = true;
    uint32_t t0 = time_us_32();
    bool late = t0 - last > POLL_LATE_US, any;
    do
    {
        any = false;
        if (BTController == BTC_CHIP)
        {
            if (chip_sent)
                chip_sent = false, any = true, to_stack(BTC_EVT, sent, 2);
        }
        else if (phantom)
            any = phantom_poll();
        else
            any = usbbt_poll(to_stack);
        any |= run_loop_poll();
        if (!any && (BTController == BTC_CHIP || phantom || !(usbbt_sending() || (late && bt_audio_packet_waiting()))))
            break;
    } while (time_us_32() - t0 < POLL_US);
    last = time_us_32();
    polling = false;
}

/* ---- the bond store, by radio ----
   BTstack keeps its Classic link keys under the tags BTL and a number, and its LE bonds under BTD and a number. A dongle's
   are kept as BTl and BTd, beside the CYW43's. */
static const btstack_tlv_t *store;
static void *store_context;
static uint32_t by_radio(uint32_t tag)
{
    uint32_t t = tag >> 8;
    return BTController == BTC_DONGLE && (t == 0x42544C || t == 0x425444) ? tag | 0x2000 : tag;
}
static int store_get(void *context, uint32_t tag, uint8_t *b, uint32_t size) { return store->get_tag(store_context, by_radio(tag), b, size); }
static int store_put(void *context, uint32_t tag, const uint8_t *b, uint32_t size) { return store->store_tag(store_context, by_radio(tag), b, size); }
static void store_delete(void *context, uint32_t tag) { store->delete_tag(store_context, by_radio(tag)); }
static const btstack_tlv_t radio_store = {store_get, store_put, store_delete};

/* ---- setting up, and changing over ---- */
extern const hal_flash_bank_t *__wrap_pico_flash_bank_instance(void); /* BTKeyboard.c: the bond store, in the options */
static void setup(void) /* pico-sdk's btstack_cyw43_init() and setup_tlv(), for either radio */
{
    static btstack_tlv_flash_bank_t tlv_context;
    if (stack_set)
        return;
    btstack_memory_init();
    btstack_run_loop_init(&run_loop);
    hci_init(&transport, NULL);
    store = btstack_tlv_flash_bank_init_instance(&tlv_context, __wrap_pico_flash_bank_instance(), NULL);
    store_context = &tlv_context;
    btstack_tlv_set_instance(&radio_store, NULL);
    hci_set_link_key_db(btstack_link_key_db_tlv_get_instance(&radio_store, NULL));
    stack_set = true;
}

/* cyw43_arch_init()'s and cyw43_arch_deinit()'s */
bool __wrap_btstack_cyw43_init(async_context_t *context)
{
    (void)context;
    arch_up = true;
    setup();
    return true;
}
void __wrap_btstack_cyw43_deinit(async_context_t *context)
{
    (void)context;
    arch_up = false;
}

void btc_chip_ready(void) { chip_ok = true; }

static void poll_until_off(void)
{
    for (uint32_t t0 = now_ms(); hci_get_state() != HCI_STATE_OFF && now_ms() - t0 < 3000;)
    {
        if (arch_up)
            cyw43_arch_poll();
        btc_poll();
    }
}

/* BTstack moved to a radio (BTC_NONE: to none), off the one it is on, whose links end */
static void run_on(int to)
{
    if (stack_up && hci_get_state() != HCI_STATE_OFF)
    {
        if (BTController == BTC_DONGLE && !usbbt_here())
            phantom = true, ph_sent = true, ph_cmd = false, ph_free = true;
        btc_lock();
        hci_power_control(HCI_POWER_OFF);
        btc_unlock();
        poll_until_off();
        phantom = false;
    }
    BTController = to;
    if (to == BTC_NONE)
        return;
    setup();
    le_device_db_tlv_configure(&radio_store, NULL); /* (it reads which bonds there are: this radio's) */
    hci_set_chipset(to == BTC_CHIP ? btstack_chipset_cyw43_instance() : NULL);
    btc_lock();
    if (stack_up)
        hci_power_control(HCI_POWER_ON);
    else
        bt_keyboard_init(); /* (registers the services, then the same) */
    stack_up = true;
    btc_unlock();
}

/* From the main loop (routinechecks), after TinyUSB's work */
void btc_service(void)
{
    static bool busy, had; /* had: the dongle here now has been looked at */
    bool here = usbbt_here();
    if (busy || locked)
        return;
#ifdef PICOMITEWEB
    if (WebInCallback)
        return;
#endif
    bool chip_may = chip_ok && now_ms() >= BOOT_WAIT_MS;
#ifdef PICOMITEWEB
    /* The boot no longer waits for the WiFi to join (net/WiFi.c), and the keyboard search listens all the time on the
       radio that is joining, so it has the radio once the first try has joined or ended (30 s) */
    if (WifiJoinFirst())
        chip_may = false;
#endif
    if (here == had && (BTController != BTC_NONE || here || !chip_may))
        return;
    busy = true;
    if (here && !had)
    {
        had = true;
        if (usbbt_prepare())
        {
            run_on(BTC_DONGLE);
            bt_notice("USB Bluetooth dongle connected\r\n> ");
        }
    }
    else if (!here && had)
    {
        had = false;
        if (BTController == BTC_DONGLE)
            run_on(BTC_NONE); /* (the CYW43's is started, if it may be, the next time) */
        bt_notice("USB Bluetooth dongle disconnected\r\n> "); /* (after its devices' own) */
    }
    if (BTController == BTC_NONE && chip_may)
        run_on(BTC_CHIP);
    busy = false;
}
