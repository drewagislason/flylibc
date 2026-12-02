/**************************************************************************************************
  FlyDbg.c - Debug printf
  Copyright (c) 2024 Drew Gislason
  license: <https://mit-license.org>

  FlyDbgPrintf() is kept in its own file so that, when linking with the flylibc.a archive, this
  object is only pulled in if the program doesn't define its own FlyDbgPrintf() (e.g. flydoc).
**************************************************************************************************/
#include <stdio.h>
#include <stdarg.h>
#include "Fly.h"

/*!------------------------------------------------------------------------------------------------
  Debug printf: prints to stderr, so debug output never mixes with a program's stdout.

  @param    szFormat    printf style format string
  @param    ...         arguments for the format
  @return   number of characters printed, or negative on error (like printf)
*///-----------------------------------------------------------------------------------------------
int FlyDbgPrintf(const char *szFormat, ...)
{
  va_list   arglist;
  int       len;

  va_start(arglist, szFormat);
  len = vfprintf(stderr, szFormat, arglist);
  va_end(arglist);
  fflush(stderr);

  return len;
}
