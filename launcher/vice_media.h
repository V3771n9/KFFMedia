/* Experimental KFFMedia test; VICE only. */
#ifndef VICE_MEDIA_H
#define VICE_MEDIA_H
#include "dir.h"
void media_select(const Directory *d);
void media_tick(void);
void media_settings(void);
#endif
