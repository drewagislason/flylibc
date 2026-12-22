/**************************************************************************************************
  FlyDtnTime.h  
  Copyright 2026 Drew Gislason  
  license: MIT <https://mit-license.org>
*///***********************************************************************************************
#ifndef FLY_DTN_TIME_H
#define FLY_DTN_TIME_H

// flylibc include files have their own C++ extern C declarations
#include "Fly.h"
#include "FlyTime.h"

// allows source to be compiled with gcc or g++ compilers
#ifdef __cplusplus
  extern "C" {
#endif


// this allows a file included in all the source to override the int64_t
// for example, if on a 32-bit system and don't need years past 
#ifndef FLY_DTNTIME_TYPE
typedef int64_t flydtntime_t;   // DTN time, milliseconds since 2000-01-01 UTC with no leap seconds
#endif

// A value of 0 means the time is unknown (RFC 9171, section 4.2.6).
#define FLY_DTN_TIME_UNKNOWN      ((flydtntime_t)0)

#define FLY_TIME_EPOCH_SIZE       26

flydtntime_t    FlyDtnTimeGet       (void);
flydtntime_t    FlyDtnTimeDiff      (flydtntime_t timeMs1, flydtntime_t timeMs2);
flydtntime_t    FlyDtnTimeDiffNow   (flydtntime_t timeMs);
void            FlyDtnTimeMsSleep   (flydtntime_t milliseconds);
int64_t         FlyDtnTimeToEpoch   (flydtntime_t milliseconds);
flydtntime_t    FlyDtnTimeFromEpoch (int64_t);

#ifdef __cplusplus
  }
#endif

#endif // FLY_DTN_TIME_H
