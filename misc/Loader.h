/* Loader.h: loadable programs (RUN "name.app"). Only in builds with LOADER defined (CMakeLists.txt LOADER_VARIANTS):
   docs/Loader_Plan.md has the design, loader/pmimg.h the file format and the services. */
#ifndef LOADER_H
#define LOADER_H
#ifdef LOADER
extern volatile int LoaderActive;           // 1 while a program runs: CheckAbort leaves a Ctrl-C to it
int LoaderIsApp(const char *fname);         // the name ends in .APP (any case)
void LoaderRun(char *fname, char *args);    // runs it with args's words as argv[1] on; returns when it ends
int LoaderApp(char *fname, char *args, int shown);  // the same: its exit code, printed if not 0 and shown
#define LOADER_MOD_USER 0                   // the USER-style modules' slots (Loader.c): USER LOAD's,
#define LOADER_MOD_GIT  1                   // and the GIT command's, A:/git/git.mod (User.c, as the CMM2's)
#define LOADER_MODS     2
const void *LoaderModuleLoad(int slot, char *fname, const void *basic);   // a module loaded into slot (the one there
                                            // dropped first): its table, or an MMBasic error
const void *LoaderModuleTable(int slot);    // slot's module's table, or NULL if none is loaded (the heap gone since)
void LoaderModuleDrop(int slot);            // slot's module gone: its forget(), its files closed, its memory freed
void *LoaderModuleEnter(int slot);          // round each call into slot's module: its services' state made the loader's,
void LoaderModuleLeave(void *was);          // and the one before put back
void LoaderModuleForget(void);              // the heap's wipe: every module gone, and the sockets and TLS they had
extern volatile int LoaderModBusy;          // 1 while one of the modules below runs: CheckAbort leaves a Ctrl-C to its poll
#define LOADER_OWN_SQL 0                    // the modules with a stack of their own: SQL's (SQL.c),
#define LOADER_OWN_TTS 1                    // PLAY TTS's (TTS.c)
#define LOADER_OWN_TTF 2                    // and the TrueType fonts' (TTF.c), which is all in the PSRAM
#define LOADER_OWNS    3
const void *LoaderOwnLoad(int m, const char *const files[2], uint32_t heap, uint32_t version, char **file);   // module m
                                            // loaded from the first of files there is (the one there dropped first), heap
                                            // its C library's heap: its table, or an MMBasic error; *file the one it was
const void *LoaderOwnTable(int m);          // its table, or NULL if it is not loaded (the heap gone since)
uint32_t LoaderOwnHeapSize(int m);          // its C library's heap's bytes
void *LoaderOwnFn(int m, const void *fn);   // fn of module m, to be called on its own stack: cast to fn's type
void LoaderOwnDrop(int m);                  // it is gone: its forget(), its memory freed
uint32_t *LoaderOwnBlocks(int m, uint32_t *a);  // its blocks of the heap into a: the place after them
int LoaderGet(int fnbr, void *dst, uint32_t n); // the open file's next n bytes into dst, in the PSRAM or not: 0 if not all read
void cmd_tts(unsigned char *p);             // PLAY TTS (TTS.c)
void TTSCheck(void);                        // the housekeeping's part: more speech made, the end seen
char *TTSDue(void);                         // the SUB of a text that has ended, still to be called, or NULL
void TTSTaken(void);                        // (it is called now)
void TTSNoneDue(void);
void TTSStopped(void);                      // the speech's sound is off (Audio.c)
void TTSDrop(void);                         // the speech stopped, and its module gone
void cmd_sql(void);                         // SQL and SQL( (SQL.c)
void fun_sql(void);
void cmd_user(void);                        // USER and USER( (User.c)
void fun_user(void);
#endif
#endif
