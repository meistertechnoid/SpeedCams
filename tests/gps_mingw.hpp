#ifdef __MINGW32__
#include <direct.h>
#include <stdlib.h>
inline int mkdir(const char *p,int) { return _mkdir(p); }
inline int setenv(const char *k,const char *v,int overwrite) {
    return !overwrite && getenv(k) ? 0 : _putenv_s(k,v);
}
#endif
