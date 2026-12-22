/**************************************************************************************************
  FlyDtnTime.c - Delayed Transaction Network
  Copyright 2026 Drew Gislason  
  License: MIT <https://mit-license.org>
*///***********************************************************************************************
// nanosleep(), srandom(): make POSIX/BSD functions visible even with -std=c99
// (_DEFAULT_SOURCE: Linux/glibc, _DARWIN_C_SOURCE: macOS)
#ifndef _DEFAULT_SOURCE
  #define _DEFAULT_SOURCE
#endif
#ifndef _DARWIN_C_SOURCE
  #define _DARWIN_C_SOURCE
#endif
#include "FlyDtnTime.h"
#include "FlyTime.h"
#include <time.h>
#include <sys/time.h>

#ifndef FLY_DTN_TIME_GET
#define FLY_DTN_TIME_GET DtnGet
#endif


/*!
  @defgroup   FlyDtnTime  Delay-Tolerant Network Time

  This defines a small set of functions for getting and comparing DTN time stamps, as defined by
  Bundle Protocol 7.

  See <https://www.rfc-editor.org/rfc/rfc9171.html>, sections 4.2.6 and 4.2.7.

  Put simply, DTN is the # of milliseconds from 2001-01-01 00:00:00, but without any leap seconds.
  This API uses signed numbers so it's range (with a 64-bit int) is about 292 million years into
  the past or future.

  It adds an API for local specific conversions to human-readable string in a form similar to ISO
  8601/RFC 3339 For example: "2026-12-19T22:02:26Z."

  The locale might be Mars, The Moon, Ceres, Ganymede (a moon of Jupiter), anywhere in the solar
  system.

  It uses Epoch time plus a table for dealing with leap seconds differences.

  See module FlyTime.c for functions to convert the date/time to string

  Small embedded systems (with no OS) may not have time functions available. This API can support
  those systems.

  Features:

  1. Embeddable: small footprint, no malloc(), redefine inputs
  2. Understands DTN time
  3. Provides locale specific API to convert to/from human readable date/time
*/

flydtntime_t DtnGet(void)
{
  flytime_t     epochTime; // from 1970, includes leap seconds
  flydtntime_t  dtnTime;

  epochTime = FlyTimeMsGet();
  dtnTime = FlyDtnTimeFromEpoch(epochTime);
  return dtnTime;
}


/*!-----------------------------------------------------------------------------------------------
  Return the current DTN time, in milliseconds.

  Note: 0 means DTN time is not availble (unknown)

  @return   # of seconds since 2001-01-01 00:00:00
*///-----------------------------------------------------------------------------------------------
flydtntime_t FlyDtnTimeGet(void)
{	
}

flydtntime_t FlyDtnTimeDiff(flydtntime_t timeMs1, flydtntime_t timeMs2)
{
}

flydtntime_t FlyDtnTimeDiffNow(flydtntime_t timeMs)
{
}

void FlyDtnTimeMsSleep(flydtntime_t milliseconds)
{
}

flyTime_t FlyDtnTimeToEpoch(flydtntime_t milliseconds)
{
}

flydtntime_t FlyDtnTimeFromEpoch(int64_t)
{
}
