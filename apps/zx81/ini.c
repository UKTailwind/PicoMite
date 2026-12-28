/* ini.c: inih's ini_parse_stream, as picozx81 uses it for config.ini: [section], name = value (or name: value), a line from ; or # a comment, and
   ; after a space the start of one. Written for apps/zx81; no code of inih's. */
#include <ctype.h>
#include <string.h>
#include "ini.h"

static char *trimmed(char *s) {
    while(*s && isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while(e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

/* 0, or the number of the first line that is wrong (the rest are still read) */
int ini_parse_stream(ini_reader reader, void *stream, ini_handler handler, void *user) {
    char line[256], section[96] = "";
    int n = 0, error = 0;
    while(reader(line, sizeof(line), stream) != NULL) {
        char *s = line;
        n++;
        if(n == 1 && memcmp(s, "\xEF\xBB\xBF", 3) == 0) s += 3;   /* (a UTF-8 mark) */
        s = trimmed(s);
        if(*s == 0 || *s == ';' || *s == '#') continue;
        for(char *c = s + 1; *c; c++) if(*c == ';' && isspace((unsigned char)c[-1])) { *c = 0; break; }
        s = trimmed(s);
        if(*s == '[') {
            char *e = strchr(s, ']');
            if(e == NULL) { if(!error) error = n; continue; }
            *e = 0;
            strncpy(section, s + 1, sizeof(section) - 1);
            section[sizeof(section) - 1] = 0;
            continue;
        }
        char *eq = strpbrk(s, "=:");
        if(eq == NULL) { if(!error) error = n; continue; }
        *eq = 0;
        if(!handler(user, section, trimmed(s), trimmed(eq + 1)) && !error) error = n;
    }
    return error;
}
