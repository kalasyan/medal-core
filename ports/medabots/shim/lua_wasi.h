// What wasi-libc leaves out of ISO C, for Lua's os / io libraries (a mod's sandbox has neither).
#include <stdio.h>
#include <stdlib.h>
#undef L_tmpnam
#define L_tmpnam 32
#define tmpnam(b) ((char *)0)
#define tmpfile() ((FILE *)0)
#define system(c) (-1)
