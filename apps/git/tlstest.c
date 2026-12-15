/* tlstest.c: services version 27's TLS (tls_ca and sock_tls, Src/net/LoaderNet.c) tried: an HTTPS GET with the
   server's certificate checked. Step 1 of docs/Git_Plan.md, and its test since.
       RUN "tlstest.app", [host [, path [, cafile [, name]]]]
   host api.github.com, path /zen and cafile A:/git/cacert.pem if left out. name, if given, is the name the
   certificate is checked against in place of host: a wrong one must be refused. cafile "-" gives no bundle, which
   sock_tls must refuse. It prints each step's result and time, then the reply. MIT License, as cmm2img.h. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cmm2.h"

static unsigned long ms(uint64_t t0) { return (unsigned long)((cmm2->micros() - t0) / 1000); }

int main(int argc, char **argv) {
    const char *host = argc > 1 ? argv[1] : "api.github.com";
    const char *path = argc > 2 ? argv[2] : "/zen";
    const char *ca = argc > 3 ? argv[3] : "A:/git/cacert.pem";
    const char *name = argc > 4 ? argv[4] : host;
    static uint8_t buf[4096];
    uint8_t ip[4];
    uint64_t t0;
    int r, h, st;
#ifdef PMIMG_API_VERSION                                    /* (the PicoMite's: the table's size, after 8.00.00RC5) */
    if (cmm2->size < offsetof(struct cmm2_services, sock_tls) + sizeof(cmm2->sock_tls)) {
        printf("tlstest needs a firmware with TLS for programs (after 8.00.00RC5)\n");
        return 1;
    }
#else
    if (cmm2->version < 27) {
        printf("tlstest needs services version 27: this firmware has %lu\n", (unsigned long)cmm2->version);
        return 1;
    }
#endif
    if (strcmp(ca, "-")) {                                  /* the bundle */
        FILE *f = fopen(ca, "rb");
        char *pem;
        long n;
        if (f == NULL) { printf("cannot open %s\n", ca); return 1; }
        fseek(f, 0, SEEK_END);
        n = ftell(f);
        fseek(f, 0, SEEK_SET);
        pem = malloc(n);
        if (pem == NULL || fread(pem, 1, n, f) != (size_t)n) { printf("cannot read %s\n", ca); return 1; }
        fclose(f);
        t0 = cmm2->micros();
        r = cmm2->tls_ca(pem, (int)n);
        printf("tls_ca(%s, %ld bytes): %d, %lu ms\n", ca, n, r, ms(t0));
        free(pem);
        if (r) return 1;
    } else printf("no bundle\n");
    t0 = cmm2->micros();                                     /* the address */
    while ((r = cmm2->net_dns(host, ip)) == 1) {
        cmm2->net_poll();
        if (ms(t0) > 10000) { printf("DNS: no answer for %s\n", host); return 1; }
    }
    if (r) { printf("DNS: %s not found (%d)\n", host, r); return 1; }
    printf("DNS: %s is %d.%d.%d.%d, %lu ms\n", host, ip[0], ip[1], ip[2], ip[3], ms(t0));
    h = cmm2->sock_open(1);
    if (h < 0) { printf("sock_open: %d\n", h); return 1; }
    r = cmm2->sock_tls(h, name);
    printf("sock_tls(%d, %s): %d\n", h, name, r);
    if (r) { cmm2->sock_close(h); cmm2->tls_ca(NULL, 0); return 1; }
    t0 = cmm2->micros();                                     /* the connection and the handshake */
    r = cmm2->sock_connect(h, ip, 443);
    if (r) { printf("sock_connect: %d\n", r); cmm2->sock_close(h); return 1; }
    while ((st = cmm2->sock_state(h)) < 0 || !(st & 1)) {   /* (an error first: -103 has its low bit set) */
        if (st < 0) { printf("refused after %lu ms: %d\n", ms(t0), st); cmm2->sock_close(h); cmm2->tls_ca(NULL, 0); return 1; }
        cmm2->net_poll();
        if (ms(t0) > 20000) { printf("no connection in 20 s\n"); cmm2->sock_close(h); return 1; }
    }
    printf("connected, handshake done: %lu ms\n", ms(t0));
    r = snprintf((char *)buf, sizeof(buf), "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: CMM2-tlstest\r\nAccept: */*\r\n"
                 "Connection: close\r\n\r\n", path, host);
    for (int sent = 0; sent < r; ) {
        int k = cmm2->sock_send(h, buf + sent, r - sent, NULL, 0);
        if (k < 0) { printf("sock_send: %d\n", k); cmm2->sock_close(h); return 1; }
        sent += k;
        cmm2->net_poll();
    }
    t0 = cmm2->micros();                                     /* the reply, until the server closes */
    long total = 0;
    for (;;) {
        int k = cmm2->sock_recv(h, buf, sizeof(buf) - 1, NULL, NULL);
        if (k > 0) {
            buf[k] = 0;
            fputs((char *)buf, stdout);
            total += k;
        } else if (k == 0) break;
        else if (k == -11) {
            cmm2->net_poll();
            if (ms(t0) > 20000) { printf("\nno more in 20 s\n"); break; }
        } else { printf("\nsock_recv: %d\n", k); break; }
    }
    printf("\n%ld bytes, %lu ms\n", total, ms(t0));
    cmm2->sock_close(h);
    printf("tls_ca(NULL): %d\n", cmm2->tls_ca(NULL, 0));
    return 0;
}
