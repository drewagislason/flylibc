/**************************************************************************************************
  @file FlyDtnTime.h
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

// this allows a file included in all the source to override the int64_t,
// for example on a 32-bit system with a reduced range
#ifndef FLY_DTNTIME_TYPE
typedef int64_t flydtntime_t;   // DTN time: TAI-rate milliseconds since 2000-01-01 00:00:00 UTC
#endif

// A value of 0 means the time is unknown (RFC 9171, section 4.2.6).
#define FLY_DTN_TIME_UNKNOWN        ((flydtntime_t)0)

// Unix epoch milliseconds of the DTN epoch, 2000-01-01 00:00:00 UTC
#define FLY_DTN_TIME_EPOCH_UNIX_MS  946684800000LL

// TAI minus UTC in seconds at the DTN epoch, 2000-01-01 00:00:00 UTC
#define FLY_DTN_TIME_EPOCH_LEAP_SEC 32

// Size of an ISO 8601 UTC string with milliseconds, including NUL: "2026-12-22T19:49:04.123Z"
#define FLY_DTN_TIME_ISO_SIZE       25

flydtntime_t    FlyDtnTimeGet         (void);
flydtntime_t    FlyDtnTimeDiff        (flydtntime_t timeMs1, flydtntime_t timeMs2);
flydtntime_t    FlyDtnTimeDiffNow     (flydtntime_t timeMs);
void            FlyDtnTimeMsSleep     (flydtntime_t milliseconds);
int64_t         FlyDtnTimeToEpoch     (flydtntime_t dtnMs);
flydtntime_t    FlyDtnTimeFromEpoch   (int64_t epochMs);
int             FlyDtnTimeLeapSeconds (int64_t epochMs);
void            FlyDtnTimeStrIso      (flydtntime_t dtnMs, char *szDst, size_t size);

#ifdef __cplusplus
  }
#endif

#endif // FLY_DTN_TIME_H
