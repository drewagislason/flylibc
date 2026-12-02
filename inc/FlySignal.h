/**************************************************************************************************
  FlySignal.c
  Copyright 2024 Drew Gislason  
  license: <https://mit-license.org>
*///***********************************************************************************************
#ifndef FLY_SIGNAL_H
#define FLY_SIGNAL_H

#include "Fly.h"
#include <signal.h>

// allows source to be compiled with gcc or g++ compilers
#ifdef __cplusplus
  extern "C" {
#endif

#define FLYSIG_MAX_STACK_FRAMES  128
#define FLYSIG_MAX_RESTORE       8      // max # of FlySigAddRestore() registrations

typedef int  (*pfnFlySigOnExit_t)  (int sig);

// Restore/resume callbacks. Called from signal handlers, so they MUST be async-signal-safe (e.g.
// tcsetattr(), write(); no printf(), malloc()) and idempotent (may be called more than once).
// sig is 0 for normal exit (atexit), SIGTSTP for suspend, or the fatal signal number.
typedef void (*pfnFlySigRestore_t) (int sig);
typedef void (*pfnFlySigResume_t)  (int sig);

void    FlySigSetExit       (const char *szProgName, pfnFlySigOnExit_t pfnSigOnExit);
void    FlySigStackTrace    (void);
bool_t  FlySigAddRestore    (pfnFlySigRestore_t pfnRestore, pfnFlySigResume_t pfnResume);
void    FlySigRemoveRestore (pfnFlySigRestore_t pfnRestore);
void    FlySigRestoreAll    (int sig);

#ifdef __cplusplus
  }
#endif

#endif // FLY_SIGNAL_H
