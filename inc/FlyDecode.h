/**************************************************************************************************
  FlyDecode.h
  Copyright (c) 2026 Drew Gislason
  license: MIT <https://mit-license.org>
*///***********************************************************************************************

#ifndef FLY_DECODE_H
#define FLY_DECODE_H
#include "Fly.h"

// allows source to be compiled with gcc or g++ compilers
#ifdef __cplusplus
  extern "C" {
#endif

#ifdef FLY_FLOAT
char * FlyEncodeDouble(char uint8_t *pDst, double f);
char * FlyDecodeDouble(double *pNum, const char uint8_t *pBytes);
#endif

char * FlyEncodeInt8(char uint8_t *pDst, int8_t i);
char * FlyDecodeInt8(int8_t *pNum, const char uint8_t *pBytes);
char * FlyEncodeUnt16(char uint8_t *pDst, uint16_t i);
char * FlyDecodeUnt16(uint16_t *pNum, const char uint8_t *pBytes);

// allows source to be compiled with gcc or g++ compilers
#ifdef __cplusplus
  }
#endif

#endif // FLY_DECODE_H
