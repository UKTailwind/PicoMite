/***********************************************************************************************************************
PicoMite MMBasic

uw_dispatch.c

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
/* The network code's calls to lwIP, mbedTLS and the radio chip's driver, each sent to the USB Wi-Fi adapter's stand-in
   (uw_..., net/USBWiFi.c) when the WiFi is the adapter, or to the real one (the chip's) otherwise: the PC3 build
   (USBWIFI_DUAL), on a board without the chip (a Pico Computer 2, the RP2350pc). Each is a --wrap of the linker's
   (CMakeLists.txt), so lwIP's own files and the network code are unchanged. Only one WiFi is ever in use, chosen once at
   the start (radioready: 1 the chip, 2 the adapter), so one test decides; a pcb never passes from one to the other.
   cyw43_arch_poll is net/WiFi.c's wrap. The CMM2's Src/net/uw_dispatch.c, made by a script from the list of stand-ins. */
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "lwip/raw.h"
#include "lwip/dns.h"
#include "lwip/dhcp.h"
#include "lwip/netif.h"
#include "lwip/altcp.h"
#include "lwip/altcp_tls.h"
#include "mbedtls/ssl.h"
#include "pico/cyw43_arch.h"

extern int radioready; // (PicoMite.c) 2: the WiFi is the USB adapter (usbwifi_take): its stand-ins answer every call below
#define WifiOnAdapter (radioready == 2)

struct tcp_pcb *__real_tcp_new_ip_type(u8_t type);
struct tcp_pcb *uw_tcp_new_ip_type(u8_t type);
struct tcp_pcb *__wrap_tcp_new_ip_type(u8_t type)
{
    if (WifiOnAdapter)
    {
        return uw_tcp_new_ip_type(type);
    }
    return __real_tcp_new_ip_type(type);
}

struct tcp_pcb *__real_tcp_new(void);
struct tcp_pcb *uw_tcp_new(void);
struct tcp_pcb *__wrap_tcp_new(void)
{
    if (WifiOnAdapter)
    {
        return uw_tcp_new();
    }
    return __real_tcp_new();
}

void __real_tcp_arg(struct tcp_pcb *pcb, void *arg);
void uw_tcp_arg(struct tcp_pcb *pcb, void *arg);
void __wrap_tcp_arg(struct tcp_pcb *pcb, void *arg)
{
    if (WifiOnAdapter)
    {
        uw_tcp_arg(pcb, arg);
        return;
    }
    __real_tcp_arg(pcb, arg);
}

void __real_tcp_recv(struct tcp_pcb *pcb, tcp_recv_fn recv);
void uw_tcp_recv(struct tcp_pcb *pcb, tcp_recv_fn recv);
void __wrap_tcp_recv(struct tcp_pcb *pcb, tcp_recv_fn recv)
{
    if (WifiOnAdapter)
    {
        uw_tcp_recv(pcb, recv);
        return;
    }
    __real_tcp_recv(pcb, recv);
}

void __real_tcp_sent(struct tcp_pcb *pcb, tcp_sent_fn sent);
void uw_tcp_sent(struct tcp_pcb *pcb, tcp_sent_fn sent);
void __wrap_tcp_sent(struct tcp_pcb *pcb, tcp_sent_fn sent)
{
    if (WifiOnAdapter)
    {
        uw_tcp_sent(pcb, sent);
        return;
    }
    __real_tcp_sent(pcb, sent);
}

void __real_tcp_err(struct tcp_pcb *pcb, tcp_err_fn err);
void uw_tcp_err(struct tcp_pcb *pcb, tcp_err_fn err);
void __wrap_tcp_err(struct tcp_pcb *pcb, tcp_err_fn err)
{
    if (WifiOnAdapter)
    {
        uw_tcp_err(pcb, err);
        return;
    }
    __real_tcp_err(pcb, err);
}

void __real_tcp_poll(struct tcp_pcb *pcb, tcp_poll_fn poll, u8_t interval);
void uw_tcp_poll(struct tcp_pcb *pcb, tcp_poll_fn poll, u8_t interval);
void __wrap_tcp_poll(struct tcp_pcb *pcb, tcp_poll_fn poll, u8_t interval)
{
    if (WifiOnAdapter)
    {
        uw_tcp_poll(pcb, poll, interval);
        return;
    }
    __real_tcp_poll(pcb, poll, interval);
}

void __real_tcp_accept(struct tcp_pcb *pcb, tcp_accept_fn accept);
void uw_tcp_accept(struct tcp_pcb *pcb, tcp_accept_fn accept);
void __wrap_tcp_accept(struct tcp_pcb *pcb, tcp_accept_fn accept)
{
    if (WifiOnAdapter)
    {
        uw_tcp_accept(pcb, accept);
        return;
    }
    __real_tcp_accept(pcb, accept);
}

void __real_tcp_setprio(struct tcp_pcb *pcb, u8_t prio);
void uw_tcp_setprio(struct tcp_pcb *pcb, u8_t prio);
void __wrap_tcp_setprio(struct tcp_pcb *pcb, u8_t prio)
{
    if (WifiOnAdapter)
    {
        uw_tcp_setprio(pcb, prio);
        return;
    }
    __real_tcp_setprio(pcb, prio);
}

err_t __real_tcp_bind(struct tcp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port);
err_t uw_tcp_bind(struct tcp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port);
err_t __wrap_tcp_bind(struct tcp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port)
{
    if (WifiOnAdapter)
    {
        return uw_tcp_bind(pcb, ipaddr, port);
    }
    return __real_tcp_bind(pcb, ipaddr, port);
}

struct tcp_pcb *__real_tcp_listen_with_backlog_and_err(struct tcp_pcb *pcb, u8_t backlog, err_t *err);
struct tcp_pcb *uw_tcp_listen_with_backlog_and_err(struct tcp_pcb *pcb, u8_t backlog, err_t *err);
struct tcp_pcb *__wrap_tcp_listen_with_backlog_and_err(struct tcp_pcb *pcb, u8_t backlog, err_t *err)
{
    if (WifiOnAdapter)
    {
        return uw_tcp_listen_with_backlog_and_err(pcb, backlog, err);
    }
    return __real_tcp_listen_with_backlog_and_err(pcb, backlog, err);
}

struct tcp_pcb *__real_tcp_listen_with_backlog(struct tcp_pcb *pcb, u8_t backlog);
struct tcp_pcb *uw_tcp_listen_with_backlog(struct tcp_pcb *pcb, u8_t backlog);
struct tcp_pcb *__wrap_tcp_listen_with_backlog(struct tcp_pcb *pcb, u8_t backlog)
{
    if (WifiOnAdapter)
    {
        return uw_tcp_listen_with_backlog(pcb, backlog);
    }
    return __real_tcp_listen_with_backlog(pcb, backlog);
}

err_t __real_tcp_connect(struct tcp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port, tcp_connected_fn connected);
err_t uw_tcp_connect(struct tcp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port, tcp_connected_fn connected);
err_t __wrap_tcp_connect(struct tcp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port, tcp_connected_fn connected)
{
    if (WifiOnAdapter)
    {
        return uw_tcp_connect(pcb, ipaddr, port, connected);
    }
    return __real_tcp_connect(pcb, ipaddr, port, connected);
}

err_t __real_tcp_write(struct tcp_pcb *pcb, const void *dataptr, u16_t len, u8_t apiflags);
err_t uw_tcp_write(struct tcp_pcb *pcb, const void *dataptr, u16_t len, u8_t apiflags);
err_t __wrap_tcp_write(struct tcp_pcb *pcb, const void *dataptr, u16_t len, u8_t apiflags)
{
    if (WifiOnAdapter)
    {
        return uw_tcp_write(pcb, dataptr, len, apiflags);
    }
    return __real_tcp_write(pcb, dataptr, len, apiflags);
}

err_t __real_tcp_output(struct tcp_pcb *pcb);
err_t uw_tcp_output(struct tcp_pcb *pcb);
err_t __wrap_tcp_output(struct tcp_pcb *pcb)
{
    if (WifiOnAdapter)
    {
        return uw_tcp_output(pcb);
    }
    return __real_tcp_output(pcb);
}

void __real_tcp_recved(struct tcp_pcb *pcb, u16_t len);
void uw_tcp_recved(struct tcp_pcb *pcb, u16_t len);
void __wrap_tcp_recved(struct tcp_pcb *pcb, u16_t len)
{
    if (WifiOnAdapter)
    {
        uw_tcp_recved(pcb, len);
        return;
    }
    __real_tcp_recved(pcb, len);
}

err_t __real_tcp_close(struct tcp_pcb *pcb);
err_t uw_tcp_close(struct tcp_pcb *pcb);
err_t __wrap_tcp_close(struct tcp_pcb *pcb)
{
    if (WifiOnAdapter)
    {
        return uw_tcp_close(pcb);
    }
    return __real_tcp_close(pcb);
}

err_t __real_tcp_shutdown(struct tcp_pcb *pcb, int shut_rx, int shut_tx);
err_t uw_tcp_shutdown(struct tcp_pcb *pcb, int shut_rx, int shut_tx);
err_t __wrap_tcp_shutdown(struct tcp_pcb *pcb, int shut_rx, int shut_tx)
{
    if (WifiOnAdapter)
    {
        return uw_tcp_shutdown(pcb, shut_rx, shut_tx);
    }
    return __real_tcp_shutdown(pcb, shut_rx, shut_tx);
}

void __real_tcp_abort(struct tcp_pcb *pcb);
void uw_tcp_abort(struct tcp_pcb *pcb);
void __wrap_tcp_abort(struct tcp_pcb *pcb)
{
    if (WifiOnAdapter)
    {
        uw_tcp_abort(pcb);
        return;
    }
    __real_tcp_abort(pcb);
}

err_t __real_tcp_tcp_get_tcp_addrinfo(struct tcp_pcb *pcb, int local, ip_addr_t *addr, u16_t *port);
err_t uw_tcp_tcp_get_tcp_addrinfo(struct tcp_pcb *pcb, int local, ip_addr_t *addr, u16_t *port);
err_t __wrap_tcp_tcp_get_tcp_addrinfo(struct tcp_pcb *pcb, int local, ip_addr_t *addr, u16_t *port)
{
    if (WifiOnAdapter)
    {
        return uw_tcp_tcp_get_tcp_addrinfo(pcb, local, addr, port);
    }
    return __real_tcp_tcp_get_tcp_addrinfo(pcb, local, addr, port);
}

struct udp_pcb *__real_udp_new_ip_type(u8_t type);
struct udp_pcb *uw_udp_new_ip_type(u8_t type);
struct udp_pcb *__wrap_udp_new_ip_type(u8_t type)
{
    if (WifiOnAdapter)
    {
        return uw_udp_new_ip_type(type);
    }
    return __real_udp_new_ip_type(type);
}

struct udp_pcb *__real_udp_new(void);
struct udp_pcb *uw_udp_new(void);
struct udp_pcb *__wrap_udp_new(void)
{
    if (WifiOnAdapter)
    {
        return uw_udp_new();
    }
    return __real_udp_new();
}

err_t __real_udp_bind(struct udp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port);
err_t uw_udp_bind(struct udp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port);
err_t __wrap_udp_bind(struct udp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port)
{
    if (WifiOnAdapter)
    {
        return uw_udp_bind(pcb, ipaddr, port);
    }
    return __real_udp_bind(pcb, ipaddr, port);
}

err_t __real_udp_connect(struct udp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port);
err_t uw_udp_connect(struct udp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port);
err_t __wrap_udp_connect(struct udp_pcb *pcb, const ip_addr_t *ipaddr, u16_t port)
{
    if (WifiOnAdapter)
    {
        return uw_udp_connect(pcb, ipaddr, port);
    }
    return __real_udp_connect(pcb, ipaddr, port);
}

void __real_udp_disconnect(struct udp_pcb *pcb);
void uw_udp_disconnect(struct udp_pcb *pcb);
void __wrap_udp_disconnect(struct udp_pcb *pcb)
{
    if (WifiOnAdapter)
    {
        uw_udp_disconnect(pcb);
        return;
    }
    __real_udp_disconnect(pcb);
}

void __real_udp_recv(struct udp_pcb *pcb, udp_recv_fn recv, void *recv_arg);
void uw_udp_recv(struct udp_pcb *pcb, udp_recv_fn recv, void *recv_arg);
void __wrap_udp_recv(struct udp_pcb *pcb, udp_recv_fn recv, void *recv_arg)
{
    if (WifiOnAdapter)
    {
        uw_udp_recv(pcb, recv, recv_arg);
        return;
    }
    __real_udp_recv(pcb, recv, recv_arg);
}

err_t __real_udp_sendto(struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *dst_ip, u16_t dst_port);
err_t uw_udp_sendto(struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *dst_ip, u16_t dst_port);
err_t __wrap_udp_sendto(struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *dst_ip, u16_t dst_port)
{
    if (WifiOnAdapter)
    {
        return uw_udp_sendto(pcb, p, dst_ip, dst_port);
    }
    return __real_udp_sendto(pcb, p, dst_ip, dst_port);
}

err_t __real_udp_send(struct udp_pcb *pcb, struct pbuf *p);
err_t uw_udp_send(struct udp_pcb *pcb, struct pbuf *p);
err_t __wrap_udp_send(struct udp_pcb *pcb, struct pbuf *p)
{
    if (WifiOnAdapter)
    {
        return uw_udp_send(pcb, p);
    }
    return __real_udp_send(pcb, p);
}

void __real_udp_remove(struct udp_pcb *pcb);
void uw_udp_remove(struct udp_pcb *pcb);
void __wrap_udp_remove(struct udp_pcb *pcb)
{
    if (WifiOnAdapter)
    {
        uw_udp_remove(pcb);
        return;
    }
    __real_udp_remove(pcb);
}

struct raw_pcb *__real_raw_new(u8_t proto);
struct raw_pcb *uw_raw_new(u8_t proto);
struct raw_pcb *__wrap_raw_new(u8_t proto)
{
    if (WifiOnAdapter)
    {
        return uw_raw_new(proto);
    }
    return __real_raw_new(proto);
}

err_t __real_raw_bind(struct raw_pcb *pcb, const ip_addr_t *ipaddr);
err_t uw_raw_bind(struct raw_pcb *pcb, const ip_addr_t *ipaddr);
err_t __wrap_raw_bind(struct raw_pcb *pcb, const ip_addr_t *ipaddr)
{
    if (WifiOnAdapter)
    {
        return uw_raw_bind(pcb, ipaddr);
    }
    return __real_raw_bind(pcb, ipaddr);
}

void __real_raw_recv(struct raw_pcb *pcb, raw_recv_fn recv, void *recv_arg);
void uw_raw_recv(struct raw_pcb *pcb, raw_recv_fn recv, void *recv_arg);
void __wrap_raw_recv(struct raw_pcb *pcb, raw_recv_fn recv, void *recv_arg)
{
    if (WifiOnAdapter)
    {
        uw_raw_recv(pcb, recv, recv_arg);
        return;
    }
    __real_raw_recv(pcb, recv, recv_arg);
}

err_t __real_raw_sendto(struct raw_pcb *pcb, struct pbuf *p, const ip_addr_t *ipaddr);
err_t uw_raw_sendto(struct raw_pcb *pcb, struct pbuf *p, const ip_addr_t *ipaddr);
err_t __wrap_raw_sendto(struct raw_pcb *pcb, struct pbuf *p, const ip_addr_t *ipaddr)
{
    if (WifiOnAdapter)
    {
        return uw_raw_sendto(pcb, p, ipaddr);
    }
    return __real_raw_sendto(pcb, p, ipaddr);
}

void __real_raw_remove(struct raw_pcb *pcb);
void uw_raw_remove(struct raw_pcb *pcb);
void __wrap_raw_remove(struct raw_pcb *pcb)
{
    if (WifiOnAdapter)
    {
        uw_raw_remove(pcb);
        return;
    }
    __real_raw_remove(pcb);
}

err_t __real_dns_gethostbyname(const char *hostname, ip_addr_t *addr, dns_found_callback found, void *callback_arg);
err_t uw_dns_gethostbyname(const char *hostname, ip_addr_t *addr, dns_found_callback found, void *callback_arg);
err_t __wrap_dns_gethostbyname(const char *hostname, ip_addr_t *addr, dns_found_callback found, void *callback_arg)
{
    if (WifiOnAdapter)
    {
        return uw_dns_gethostbyname(hostname, addr, found, callback_arg);
    }
    return __real_dns_gethostbyname(hostname, addr, found, callback_arg);
}

const ip_addr_t *__real_dns_getserver(u8_t numdns);
const ip_addr_t *uw_dns_getserver(u8_t numdns);
const ip_addr_t *__wrap_dns_getserver(u8_t numdns)
{
    if (WifiOnAdapter)
    {
        return uw_dns_getserver(numdns);
    }
    return __real_dns_getserver(numdns);
}

void __real_dns_setserver(u8_t numdns, const ip_addr_t *dnsserver);
void uw_dns_setserver(u8_t numdns, const ip_addr_t *dnsserver);
void __wrap_dns_setserver(u8_t numdns, const ip_addr_t *dnsserver)
{
    if (WifiOnAdapter)
    {
        uw_dns_setserver(numdns, dnsserver);
        return;
    }
    __real_dns_setserver(numdns, dnsserver);
}

void __real_netif_set_addr(struct netif *netif, const ip4_addr_t *ipaddr, const ip4_addr_t *netmask, const ip4_addr_t *gw);
void uw_netif_set_addr(struct netif *netif, const ip4_addr_t *ipaddr, const ip4_addr_t *netmask, const ip4_addr_t *gw);
void __wrap_netif_set_addr(struct netif *netif, const ip4_addr_t *ipaddr, const ip4_addr_t *netmask, const ip4_addr_t *gw)
{
    if (WifiOnAdapter)
    {
        uw_netif_set_addr(netif, ipaddr, netmask, gw);
        return;
    }
    __real_netif_set_addr(netif, ipaddr, netmask, gw);
}

err_t __real_dhcp_start(struct netif *netif);
err_t uw_dhcp_start(struct netif *netif);
err_t __wrap_dhcp_start(struct netif *netif)
{
    if (WifiOnAdapter)
    {
        return uw_dhcp_start(netif);
    }
    return __real_dhcp_start(netif);
}

void __real_dhcp_stop(struct netif *netif);
void uw_dhcp_stop(struct netif *netif);
void __wrap_dhcp_stop(struct netif *netif)
{
    if (WifiOnAdapter)
    {
        uw_dhcp_stop(netif);
        return;
    }
    __real_dhcp_stop(netif);
}

void __real_altcp_tls_free_config(struct altcp_tls_config *conf);
void uw_altcp_tls_free_config(struct altcp_tls_config *conf);
void __wrap_altcp_tls_free_config(struct altcp_tls_config *conf)
{
    if (WifiOnAdapter)
    {
        uw_altcp_tls_free_config(conf);
        return;
    }
    __real_altcp_tls_free_config(conf);
}

struct altcp_tls_config *__real_altcp_tls_create_config_client(const u8_t *cert, size_t cert_len);
struct altcp_tls_config *uw_altcp_tls_create_config_client(const u8_t *cert, size_t cert_len);
struct altcp_tls_config *__wrap_altcp_tls_create_config_client(const u8_t *cert, size_t cert_len)
{
    if (WifiOnAdapter)
    {
        return uw_altcp_tls_create_config_client(cert, cert_len);
    }
    return __real_altcp_tls_create_config_client(cert, cert_len);
}

struct altcp_pcb *__real_altcp_tls_wrap(struct altcp_tls_config *config, struct altcp_pcb *inner_pcb);
struct altcp_pcb *uw_altcp_tls_wrap(struct altcp_tls_config *config, struct altcp_pcb *inner_pcb);
struct altcp_pcb *__wrap_altcp_tls_wrap(struct altcp_tls_config *config, struct altcp_pcb *inner_pcb)
{
    if (WifiOnAdapter)
    {
        return uw_altcp_tls_wrap(config, inner_pcb);
    }
    return __real_altcp_tls_wrap(config, inner_pcb);
}

void *__real_altcp_tls_context(struct altcp_pcb *conn);
void *uw_altcp_tls_context(struct altcp_pcb *conn);
void *__wrap_altcp_tls_context(struct altcp_pcb *conn)
{
    if (WifiOnAdapter)
    {
        return uw_altcp_tls_context(conn);
    }
    return __real_altcp_tls_context(conn);
}

int __real_mbedtls_ssl_set_hostname(mbedtls_ssl_context *ssl, const char *hostname);
int uw_mbedtls_ssl_set_hostname(mbedtls_ssl_context *ssl, const char *hostname);
int __wrap_mbedtls_ssl_set_hostname(mbedtls_ssl_context *ssl, const char *hostname)
{
    if (WifiOnAdapter)
    {
        return uw_mbedtls_ssl_set_hostname(ssl, hostname);
    }
    return __real_mbedtls_ssl_set_hostname(ssl, hostname);
}

void __real_mbedtls_ssl_conf_authmode(mbedtls_ssl_config *conf, int authmode);
void uw_mbedtls_ssl_conf_authmode(mbedtls_ssl_config *conf, int authmode);
void __wrap_mbedtls_ssl_conf_authmode(mbedtls_ssl_config *conf, int authmode)
{
    if (WifiOnAdapter)
    {
        uw_mbedtls_ssl_conf_authmode(conf, authmode);
        return;
    }
    __real_mbedtls_ssl_conf_authmode(conf, authmode);
}

int __real_cyw43_arch_init(void);
int uw_cyw43_arch_init(void);
int __wrap_cyw43_arch_init(void)
{
    if (WifiOnAdapter)
    {
        return uw_cyw43_arch_init();
    }
    return __real_cyw43_arch_init();
}

int __real_cyw43_arch_init_with_country(uint32_t country);
int uw_cyw43_arch_init_with_country(uint32_t country);
int __wrap_cyw43_arch_init_with_country(uint32_t country)
{
    if (WifiOnAdapter)
    {
        return uw_cyw43_arch_init_with_country(country);
    }
    return __real_cyw43_arch_init_with_country(country);
}

void __real_cyw43_arch_deinit(void);
void uw_cyw43_arch_deinit(void);
void __wrap_cyw43_arch_deinit(void)
{
    if (WifiOnAdapter)
    {
        uw_cyw43_arch_deinit();
        return;
    }
    __real_cyw43_arch_deinit();
}

void __real_cyw43_arch_enable_sta_mode(void);
void uw_cyw43_arch_enable_sta_mode(void);
void __wrap_cyw43_arch_enable_sta_mode(void)
{
    if (WifiOnAdapter)
    {
        uw_cyw43_arch_enable_sta_mode();
        return;
    }
    __real_cyw43_arch_enable_sta_mode();
}

void __real_cyw43_arch_disable_sta_mode(void);
void uw_cyw43_arch_disable_sta_mode(void);
void __wrap_cyw43_arch_disable_sta_mode(void)
{
    if (WifiOnAdapter)
    {
        uw_cyw43_arch_disable_sta_mode();
        return;
    }
    __real_cyw43_arch_disable_sta_mode();
}

int __real_cyw43_arch_wifi_connect_timeout_ms(const char *ssid, const char *pw, uint32_t auth, uint32_t timeout);
int uw_cyw43_arch_wifi_connect_timeout_ms(const char *ssid, const char *pw, uint32_t auth, uint32_t timeout);
int __wrap_cyw43_arch_wifi_connect_timeout_ms(const char *ssid, const char *pw, uint32_t auth, uint32_t timeout)
{
    if (WifiOnAdapter)
    {
        return uw_cyw43_arch_wifi_connect_timeout_ms(ssid, pw, auth, timeout);
    }
    return __real_cyw43_arch_wifi_connect_timeout_ms(ssid, pw, auth, timeout);
}

/* cyw43_arch_lwip_begin and _end (pico/cyw43_arch.h, from net/MMTCPclient.c) take the chip's driver's lock, whose async
   context only the chip's start sets (cyw43_driver_init): on the adapter nothing, as the adapter build's own
   cyw43_arch_lwip_begin does (usbwifi/host/pico/cyw43_arch.h: poll mode, one core). Its null context was a hard fault at
   the first data a WEB TCP CLIENT received on a Pico Computer 2 (the conformance suite's tftp and webclient modules,
   19 December 2026). */
void __real_cyw43_thread_enter(void);
void __wrap_cyw43_thread_enter(void)
{
    if (WifiOnAdapter)
        return;
    __real_cyw43_thread_enter();
}

void __real_cyw43_thread_exit(void);
void __wrap_cyw43_thread_exit(void)
{
    if (WifiOnAdapter)
        return;
    __real_cyw43_thread_exit();
}

void __real_cyw43_arch_gpio_put(uint wl_gpio, bool value);
void uw_cyw43_arch_gpio_put(uint wl_gpio, bool value);
void __wrap_cyw43_arch_gpio_put(uint wl_gpio, bool value)
{
    if (WifiOnAdapter)
    {
        uw_cyw43_arch_gpio_put(wl_gpio, value);
        return;
    }
    __real_cyw43_arch_gpio_put(wl_gpio, value);
}

bool __real_cyw43_arch_gpio_get(uint wl_gpio);
bool uw_cyw43_arch_gpio_get(uint wl_gpio);
bool __wrap_cyw43_arch_gpio_get(uint wl_gpio)
{
    if (WifiOnAdapter)
    {
        return uw_cyw43_arch_gpio_get(wl_gpio);
    }
    return __real_cyw43_arch_gpio_get(wl_gpio);
}

int __real_cyw43_wifi_pm(cyw43_t *self, uint32_t pm);
int uw_cyw43_wifi_pm(cyw43_t *self, uint32_t pm);
int __wrap_cyw43_wifi_pm(cyw43_t *self, uint32_t pm)
{
    if (WifiOnAdapter)
    {
        return uw_cyw43_wifi_pm(self, pm);
    }
    return __real_cyw43_wifi_pm(self, pm);
}

int __real_cyw43_wifi_link_status(cyw43_t *self, int itf);
int uw_cyw43_wifi_link_status(cyw43_t *self, int itf);
int __wrap_cyw43_wifi_link_status(cyw43_t *self, int itf)
{
    if (WifiOnAdapter)
    {
        return uw_cyw43_wifi_link_status(self, itf);
    }
    return __real_cyw43_wifi_link_status(self, itf);
}

int __real_cyw43_tcpip_link_status(cyw43_t *self, int itf);
int uw_cyw43_tcpip_link_status(cyw43_t *self, int itf);
int __wrap_cyw43_tcpip_link_status(cyw43_t *self, int itf)
{
    if (WifiOnAdapter)
    {
        return uw_cyw43_tcpip_link_status(self, itf);
    }
    return __real_cyw43_tcpip_link_status(self, itf);
}

int __real_cyw43_wifi_leave(cyw43_t *self, int itf);
int uw_cyw43_wifi_leave(cyw43_t *self, int itf);
int __wrap_cyw43_wifi_leave(cyw43_t *self, int itf)
{
    if (WifiOnAdapter)
    {
        return uw_cyw43_wifi_leave(self, itf);
    }
    return __real_cyw43_wifi_leave(self, itf);
}

int __real_cyw43_wifi_get_rssi(cyw43_t *self, int32_t *rssi);
int uw_cyw43_wifi_get_rssi(cyw43_t *self, int32_t *rssi);
int __wrap_cyw43_wifi_get_rssi(cyw43_t *self, int32_t *rssi)
{
    if (WifiOnAdapter)
    {
        return uw_cyw43_wifi_get_rssi(self, rssi);
    }
    return __real_cyw43_wifi_get_rssi(self, rssi);
}

int __real_cyw43_ioctl(cyw43_t *self, uint32_t cmd, size_t len, uint8_t *buf, uint32_t iface);
int uw_cyw43_ioctl(cyw43_t *self, uint32_t cmd, size_t len, uint8_t *buf, uint32_t iface);
int __wrap_cyw43_ioctl(cyw43_t *self, uint32_t cmd, size_t len, uint8_t *buf, uint32_t iface)
{
    if (WifiOnAdapter)
    {
        return uw_cyw43_ioctl(self, cmd, len, buf, iface);
    }
    return __real_cyw43_ioctl(self, cmd, len, buf, iface);
}

int __real_cyw43_wifi_scan(cyw43_t *self, cyw43_wifi_scan_options_t *opts, void *env, int (*result_cb)(void *, const cyw43_ev_scan_result_t *));
int uw_cyw43_wifi_scan(cyw43_t *self, cyw43_wifi_scan_options_t *opts, void *env, int (*result_cb)(void *, const cyw43_ev_scan_result_t *));
int __wrap_cyw43_wifi_scan(cyw43_t *self, cyw43_wifi_scan_options_t *opts, void *env, int (*result_cb)(void *, const cyw43_ev_scan_result_t *))
{
    if (WifiOnAdapter)
    {
        return uw_cyw43_wifi_scan(self, opts, env, result_cb);
    }
    return __real_cyw43_wifi_scan(self, opts, env, result_cb);
}
