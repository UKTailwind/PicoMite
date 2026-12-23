/* sdpsram.c: does a file transfer straight to or from the PSRAM work? A test for the PicoMite's card drivers, written
   when codecbench's reads came back short on a PicoMitePC3 with OPTION SDCARD SDIO (7 December 2026). It showed the
   SDIO driver's fault that commit a23b7fb put right (V8.00.00RC2): every line is right from then on, and on SPI.
   MIT License, as pmimg.h.

     python tools/sdk/build.py apps/codecbench/out/sdpsram.app apps/codecbench/sdpsram.c --api 1 --psram
     RUN "B:/sdpsram.app", "B:/sdpsram.tmp"            (or "B:/sdpsram.tmp 4096" for 4 MB each time)

   It writes a 64 KB pattern from a buffer in the SRAM (on its stack), then reads it back into the SRAM and into the PSRAM, in
   pieces of several sizes; then writes it from the PSRAM and reads that back into the SRAM. Each line says what
   read() or write() returned and whether the bytes were right. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

static uint32_t SIZE = 65536;                   /* (or the second argument, in KB) */
static uint8_t pattern(uint32_t i) { return (uint8_t)(i * 2654435761u >> 24); }

static const char *where(const void *p) { return (uintptr_t)p - 0x11000000u < 0x01000000u ? "PSRAM" : "SRAM"; }

/* the file read in pieces of piece bytes into buf (of size at least piece), compared with the pattern */
static void read_test(const char *name, uint8_t *buf, int piece) {
    int fd = open(name, O_RDONLY), r = 0, bad = 0;
    uint32_t pos = 0;
    if(fd < 0) { printf("  open: %s\n", strerror(errno)); return; }
    while(pos < SIZE) {
        memset(buf, 0xEE, (size_t)piece);
        r = read(fd, buf, (size_t)piece);
        if(r <= 0) break;
        for(int i = 0; i < r; i++) bad += buf[i] != pattern(pos + (uint32_t)i);
        pos += (uint32_t)r;
    }
    close(fd);
    printf("  read into %-5s %5d at a time: %6lu of %lu bytes, %d wrong%s%s\n", where(buf), piece, (unsigned long)pos, (unsigned long)SIZE,
           bad, r < 0 ? ", error: " : "", r < 0 ? strerror(errno) : "");
}

static int write_test(const char *name, uint8_t *buf, int piece) {
    int fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0666), r = 0;
    uint32_t pos = 0;
    if(fd < 0) { printf("  open for writing: %s\n", strerror(errno)); return -1; }
    while(pos < SIZE) {
        for(int i = 0; i < piece; i++) buf[i] = pattern(pos + (uint32_t)i);
        r = write(fd, buf, (size_t)piece);
        if(r <= 0) break;
        pos += (uint32_t)r;
    }
    close(fd);
    printf("  written from %-5s %5d at a time: %6lu of %lu bytes%s%s\n", where(buf), piece, (unsigned long)pos, (unsigned long)SIZE,
           r < 0 ? ", error: " : "", r < 0 ? strerror(errno) : "");
    return pos == SIZE ? 0 : -1;
}

int main(int argc, char **argv) {
    static const int pieces[] = { 100, 512, 4096, 32768 };
    const char *name = argc > 1 ? argv[1] : "B:/sdpsram.tmp";
    uint8_t sram[4096];                         /* (the stack is a block of the SRAM heap, when that has 32 KB free) */
    uint8_t *psram = malloc(32768);
    if(psram == NULL) return 1;
    if(argc > 2) SIZE = (uint32_t)atoi(argv[2]) * 1024u;
    printf("sdpsram: %s, buffers at %p (%s) and %p (%s)\n", name, (void *)sram, where(sram), (void *)psram, where(psram));
    if(write_test(name, sram, 4096) == 0) {
        for(int i = 0; i < 3; i++) read_test(name, sram, pieces[i]);
        for(int i = 0; i < 4; i++) read_test(name, psram, pieces[i]);
    }
    for(int i = 1; i < 4; i++)
        if(write_test(name, psram, pieces[i]) == 0) read_test(name, sram, 4096);
    remove(name);
    free(psram);
    return 0;
}
