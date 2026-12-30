/* gb_files.h: gb_files.cpp's */
#ifndef GB_FILES_H
#define GB_FILES_H
#include <stdbool.h>
#include <stdint.h>
#define NAME_MAX_LEN 300                        /* a file's name with its drive and folders */
typedef struct { const void *data; uint32_t size; } file_part;
bool ends_with(const char *name, const char *ext);   /* (in either case) */
bool is_game(const char *name);                 /* .gb, .gbc or .sgb */
int32_t file_get(const char *name, void *to, uint32_t max);   /* the bytes read, -1 if it is not there */
bool file_put(const char *name, const file_part *part, int parts);
uint8_t *cartridge_get(const char *name, uint32_t *size, const char **why);
void rom_free(uint8_t *p);
#ifdef PICOMITE
bool png_put(const char *name, uint32_t w, uint32_t h, void (*row)(uint32_t y, uint8_t *rgb));   /* a picture as a PNG file */
#endif
#endif
