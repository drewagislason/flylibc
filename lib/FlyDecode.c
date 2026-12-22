/**************************************************************************************************
  FlyDecode.c
  Copyright (c) 2026 Drew Gislason
  license: MIT <https://mit-license.org>
*///***********************************************************************************************
#include "FlyDecode.h"

/*!
  @defgroup FlyDecode Encodes and decodes native types, such as uint16_t, int64_t, etc...

  Used to convert to/from a string of bytes. Also called data serialization. Handles endian.

  Can encode/decode various types of encoded numbers, such as:
  * int8_t, int16_t, uint16_t, int64_t, uint64_t, etc...
  * Big/little endian byte order
  * Variable length integers (e.g. 1,2,3,4,5,6, bytes in length)
  * Signed varints (flip flops so -1, 1 can both be encoded in a single byte)
*/
