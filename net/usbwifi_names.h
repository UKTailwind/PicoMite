/***********************************************************************************************************************
PicoMite MMBasic

usbwifi_names.h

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
/* The USB Wi-Fi adapter's stand-ins for lwIP's, mbedTLS's and the radio's calls, under their own names, in the PC3 build
   (USBWIFI_DUAL), where lwIP, mbedTLS and the radio chip's driver are all there too: net/USBWiFi.c includes this before
   every other header, so that their prototypes are renamed with them. The network code's calls reach them through the
   linker's --wrap (net/uw_dispatch.c, CMakeLists.txt) when the WiFi is the adapter (radioready 2), and the real ones
   otherwise. cyw43_arch_poll is net/WiFi.c's wrap's to send on. As the CMM2's (its Inc/net/usbwifi_names.h). */
#ifndef USBWIFI_NAMES_H
#define USBWIFI_NAMES_H
#define tcp_new_ip_type uw_tcp_new_ip_type
#define tcp_new uw_tcp_new
#define tcp_arg uw_tcp_arg
#define tcp_recv uw_tcp_recv
#define tcp_sent uw_tcp_sent
#define tcp_err uw_tcp_err
#define tcp_poll uw_tcp_poll
#define tcp_accept uw_tcp_accept
#define tcp_setprio uw_tcp_setprio
#define tcp_bind uw_tcp_bind
#define tcp_listen_with_backlog_and_err uw_tcp_listen_with_backlog_and_err
#define tcp_listen_with_backlog uw_tcp_listen_with_backlog
#define tcp_connect uw_tcp_connect
#define tcp_write uw_tcp_write
#define tcp_output uw_tcp_output
#define tcp_recved uw_tcp_recved
#define tcp_close uw_tcp_close
#define tcp_shutdown uw_tcp_shutdown
#define tcp_abort uw_tcp_abort
#define tcp_tcp_get_tcp_addrinfo uw_tcp_tcp_get_tcp_addrinfo
#define udp_new_ip_type uw_udp_new_ip_type
#define udp_new uw_udp_new
#define udp_bind uw_udp_bind
#define udp_connect uw_udp_connect
#define udp_disconnect uw_udp_disconnect
#define udp_recv uw_udp_recv
#define udp_sendto uw_udp_sendto
#define udp_send uw_udp_send
#define udp_remove uw_udp_remove
#define raw_new uw_raw_new
#define raw_bind uw_raw_bind
#define raw_recv uw_raw_recv
#define raw_sendto uw_raw_sendto
#define raw_remove uw_raw_remove
#define dns_gethostbyname uw_dns_gethostbyname
#define dns_getserver uw_dns_getserver
#define dns_setserver uw_dns_setserver
#define netif_set_addr uw_netif_set_addr
#define dhcp_start uw_dhcp_start
#define dhcp_stop uw_dhcp_stop
#define altcp_tls_free_config uw_altcp_tls_free_config
#define altcp_tls_create_config_client uw_altcp_tls_create_config_client
#define altcp_tls_wrap uw_altcp_tls_wrap
#define altcp_tls_context uw_altcp_tls_context
#define mbedtls_ssl_set_hostname uw_mbedtls_ssl_set_hostname
#define mbedtls_ssl_conf_authmode uw_mbedtls_ssl_conf_authmode
#define cyw43_arch_poll uw_cyw43_arch_poll
#define cyw43_arch_init uw_cyw43_arch_init
#define cyw43_arch_init_with_country uw_cyw43_arch_init_with_country
#define cyw43_arch_deinit uw_cyw43_arch_deinit
#define cyw43_arch_enable_sta_mode uw_cyw43_arch_enable_sta_mode
#define cyw43_arch_disable_sta_mode uw_cyw43_arch_disable_sta_mode
#define cyw43_arch_wifi_connect_timeout_ms uw_cyw43_arch_wifi_connect_timeout_ms
#define cyw43_arch_gpio_put uw_cyw43_arch_gpio_put
#define cyw43_arch_gpio_get uw_cyw43_arch_gpio_get
#define cyw43_wifi_pm uw_cyw43_wifi_pm
#define cyw43_wifi_link_status uw_cyw43_wifi_link_status
#define cyw43_tcpip_link_status uw_cyw43_tcpip_link_status
#define cyw43_wifi_leave uw_cyw43_wifi_leave
#define cyw43_wifi_get_rssi uw_cyw43_wifi_get_rssi
#define cyw43_ioctl uw_cyw43_ioctl
#define cyw43_wifi_scan uw_cyw43_wifi_scan
#endif
