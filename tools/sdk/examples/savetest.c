/*
 * savetest.c: the picture service's test (gfx_save). RUN "savetest.app", "folder" writes to that folder (the current
 * one without it): s5.png and s5.bmp of MODE 5 with a palette of its own (byte i is i, 255 - i, i ^ 0x55), s2.png of
 * MODE 2's 16 colours, s4.png and s4.bmp of MODE 4's RGB555, where the display has them, and sb.png of BASIC's screen, saved before any mode was set.
 * Then what must fail, and 100 saves for memory that is not given back. "savetest: n failed" at the end.
 */
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include "cmm2.h"

static int bad;
static void check(const char *what, int got, int want)
{
    if (got != want)
        bad++;
    printf("%s %s: %d%s%s\n", got == want ? "ok  " : "FAIL", what, got, got == -4 ? " " : "", got == -4 ? cmm2->io_error() : "");
}
static const char *in(const char *folder, const char *name)
{
    static char path[300];
    snprintf(path, sizeof(path), "%s%s%s", folder, *folder ? "/" : "", name);
    return path;
}

/* a monitor needs a few seconds to follow a change of mode */
static void settle(void)
{
    uint64_t t = cmm2->micros() + 5000000;
    while (cmm2->micros() < t)
        cmm2->poll();
}

int main(int argc, char *argv[])
{
    const char *dir = argc > 1 ? argv[1] : "";
    uint8_t rgb[768];
    static char longname[400];
    cmm2_video v;
    cmm2_stat st;
    uint64_t t;
    int i, r;
    cmm2->con_screen(0); /* (the console's text is not to be in the pictures) */
    if (cmm2->size <= offsetof(struct cmm2_services, gfx_save))
    {
        printf("savetest: this firmware has no gfx_save\n");
        return 1;
    }
    check("BASIC's screen", cmm2->gfx_save(in(dir, "sb.png")), 0);
    for (i = 0; i < 256; i++)
    {
        rgb[3 * i] = i;
        rgb[3 * i + 1] = 255 - i;
        rgb[3 * i + 2] = i ^ 0x55;
    }
    if (cmm2->video_mode(5, 8, &v) == 0)
    {
        uint8_t *fb = v.fb;
        settle();
        r = cmm2->video_palette(0, 256, rgb);
        printf("MODE 5: %dx%d, palette %d\n", (int)v.width, (int)v.height, r);
        for (uint32_t y = 0; y < v.height; y++)
            for (uint32_t x = 0; x < v.width; x++)
                fb[y * v.pitch + x] = (uint8_t)(x + 3 * y);
        cmm2->poll();
        t = cmm2->micros();
        check("MODE 5 as a PNG", cmm2->gfx_save(in(dir, "s5.png")), 0);
        printf("%d ms\n", (int)((cmm2->micros() - t) / 1000));
        check("MODE 5 as a BMP", cmm2->gfx_save(in(dir, "s5.bmp")), 0);
    }
    if (cmm2->video_mode(2, 4, &v) == 0)
    {
        uint8_t *fb = v.fb;
        settle();
        r = cmm2->video_palette(0, 16, rgb + 3 * 32); /* (colour i is palette entry 32 + i) */
        printf("MODE 2: %dx%d, palette %d\n", (int)v.width, (int)v.height, r);
        for (uint32_t y = 0; y < v.height; y++)
            for (uint32_t x = 0; x < v.width; x += 2)
                fb[y * v.pitch + x / 2] = (uint8_t)(((x + y) & 15) | ((x + 1 + y) & 15) << 4);
        check("MODE 2 as a PNG", cmm2->gfx_save(in(dir, "s2.png")), 0);
    }
    if (cmm2->video_mode(4, 16, &v) == 0)
    {
        uint16_t *fb = (uint16_t *)v.fb;
        settle();
        printf("MODE 4: %dx%d\n", (int)v.width, (int)v.height);
        for (uint32_t y = 0; y < v.height; y++)
            for (uint32_t x = 0; x < v.width; x++)
                fb[y * v.pitch / 2 + x] = (uint16_t)((x + 97 * y) & 0x7FFF); /* RGB555 */
        check("MODE 4 as a PNG", cmm2->gfx_save(in(dir, "s4.png")), 0);
        check("MODE 4 as a BMP", cmm2->gfx_save(in(dir, "s4.Bmp")), 0);
    }
    check("no name", cmm2->gfx_save(""), -3);
    check("a quote in the name", cmm2->gfx_save("a\"b.png"), -3);
    memset(longname, 'x', 300);
    check("300 characters", cmm2->gfx_save(longname), -3);
    longname[200] = 0;
    check("200 characters", cmm2->gfx_save(longname), -4);
    check("a folder that is not there", cmm2->gfx_save(in(dir, "nofolder/x.png")), -4);
    check("no extension", cmm2->gfx_save(in(dir, "sx")), 0);
    check("  .png was added", cmm2->file_stat(in(dir, "sx.png"), &st), 0);
    cmm2->file_remove(in(dir, "sx.png"));
    for (i = r = 0; i < 100 && r == 0; i++) /* (a failure each time too: its file must be closed) */
    {
        cmm2->gfx_save(in(dir, "nofolder/x.png"));
        if (i % 10 == 0)
            r = cmm2->gfx_save(in(dir, "sr.png"));
    }
    check("100 failures and 10 saves", r, 0);
    cmm2->file_remove(in(dir, "sr.png"));
    for (i = 0; i < 8; i++) /* (every handle still to be had) */
        if (cmm2->file_open(in(dir, "s5.png"), CMM2_O_READ) < 0)
            break;
    check("8 files opened after it", i, 8);
    printf("savetest: %d failed\n", bad);
    return bad;
}
