/* ini.h: the part of inih (github.com/benhoyt/inih) picozx81 uses, ini.c's */
#ifndef ZX_INI_H
#define ZX_INI_H
#ifdef __cplusplus
extern "C" {
#endif
typedef int (*ini_handler)(void *user, const char *section, const char *name, const char *value);
typedef char *(*ini_reader)(char *str, int num, void *stream);
int ini_parse_stream(ini_reader reader, void *stream, ini_handler handler, void *user);
#ifdef __cplusplus
}
#endif
#endif
