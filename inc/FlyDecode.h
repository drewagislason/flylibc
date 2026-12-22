/**************************************************************************************************
  @file FlyDecode.h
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

// Maximum encoded byte length of a 64-bit LEB128 varint (ceil(64 / 7) = 10 bytes)
#define FLY_DECODE_VARINT_MAX   10

// Fixed-width 8-bit integer encode/decode
uint8_t       *FlyEncodeInt8       (uint8_t *pDst, size_t maxLen, int8_t val);
const uint8_t *FlyDecodeInt8       (int8_t *pVal, const uint8_t *pSrc, size_t len);
uint8_t       *FlyEncodeUint8      (uint8_t *pDst, size_t maxLen, uint8_t val);
const uint8_t *FlyDecodeUint8      (uint8_t *pVal, const uint8_t *pSrc, size_t len);

// Fixed-width big-endian (network byte order, default) integer encode/decode
uint8_t       *FlyEncodeInt16      (uint8_t *pDst, size_t maxLen, int16_t val);
const uint8_t *FlyDecodeInt16      (int16_t *pVal, const uint8_t *pSrc, size_t len);
uint8_t       *FlyEncodeUint16     (uint8_t *pDst, size_t maxLen, uint16_t val);
const uint8_t *FlyDecodeUint16     (uint16_t *pVal, const uint8_t *pSrc, size_t len);

uint8_t       *FlyEncodeInt32      (uint8_t *pDst, size_t maxLen, int32_t val);
const uint8_t *FlyDecodeInt32      (int32_t *pVal, const uint8_t *pSrc, size_t len);
uint8_t       *FlyEncodeUint32     (uint8_t *pDst, size_t maxLen, uint32_t val);
const uint8_t *FlyDecodeUint32     (uint32_t *pVal, const uint8_t *pSrc, size_t len);

uint8_t       *FlyEncodeInt64      (uint8_t *pDst, size_t maxLen, int64_t val);
const uint8_t *FlyDecodeInt64      (int64_t *pVal, const uint8_t *pSrc, size_t len);
uint8_t       *FlyEncodeUint64     (uint8_t *pDst, size_t maxLen, uint64_t val);
const uint8_t *FlyDecodeUint64     (uint64_t *pVal, const uint8_t *pSrc, size_t len);

// Fixed-width little-endian (Le suffix) integer encode/decode
uint8_t       *FlyEncodeInt16Le    (uint8_t *pDst, size_t maxLen, int16_t val);
const uint8_t *FlyDecodeInt16Le    (int16_t *pVal, const uint8_t *pSrc, size_t len);
uint8_t       *FlyEncodeUint16Le   (uint8_t *pDst, size_t maxLen, uint16_t val);
const uint8_t *FlyDecodeUint16Le   (uint16_t *pVal, const uint8_t *pSrc, size_t len);

uint8_t       *FlyEncodeInt32Le    (uint8_t *pDst, size_t maxLen, int32_t val);
const uint8_t *FlyDecodeInt32Le    (int32_t *pVal, const uint8_t *pSrc, size_t len);
uint8_t       *FlyEncodeUint32Le   (uint8_t *pDst, size_t maxLen, uint32_t val);
const uint8_t *FlyDecodeUint32Le   (uint32_t *pVal, const uint8_t *pSrc, size_t len);

uint8_t       *FlyEncodeInt64Le    (uint8_t *pDst, size_t maxLen, int64_t val);
const uint8_t *FlyDecodeInt64Le    (int64_t *pVal, const uint8_t *pSrc, size_t len);
uint8_t       *FlyEncodeUint64Le   (uint8_t *pDst, size_t maxLen, uint64_t val);
const uint8_t *FlyDecodeUint64Le   (uint64_t *pVal, const uint8_t *pSrc, size_t len);

// Variable byte-length (1..8 bytes) integer encode/decode (big-endian default, plus Le)
uint8_t       *FlyEncodeUintN      (uint8_t *pDst, size_t maxLen, uint64_t val, unsigned nBytes);
const uint8_t *FlyDecodeUintN      (uint64_t *pVal, const uint8_t *pSrc, size_t len, unsigned nBytes);
uint8_t       *FlyEncodeIntN       (uint8_t *pDst, size_t maxLen, int64_t val, unsigned nBytes);
const uint8_t *FlyDecodeIntN       (int64_t *pVal, const uint8_t *pSrc, size_t len, unsigned nBytes);

uint8_t       *FlyEncodeUintNLe    (uint8_t *pDst, size_t maxLen, uint64_t val, unsigned nBytes);
const uint8_t *FlyDecodeUintNLe    (uint64_t *pVal, const uint8_t *pSrc, size_t len, unsigned nBytes);
uint8_t       *FlyEncodeIntNLe     (uint8_t *pDst, size_t maxLen, int64_t val, unsigned nBytes);
const uint8_t *FlyDecodeIntNLe     (int64_t *pVal, const uint8_t *pSrc, size_t len, unsigned nBytes);

// Varints: unsigned LEB128 and signed ZigZag+LEB128 (Google Protobuf compatible)
size_t         FlyEncodeVarUintLen (uint64_t val);
uint8_t       *FlyEncodeVarUint    (uint8_t *pDst, size_t maxLen, uint64_t val);
const uint8_t *FlyDecodeVarUint    (uint64_t *pVal, const uint8_t *pSrc, size_t len);

size_t         FlyEncodeVarIntLen  (int64_t val);
uint8_t       *FlyEncodeVarInt     (uint8_t *pDst, size_t maxLen, int64_t val);
const uint8_t *FlyDecodeVarInt     (int64_t *pVal, const uint8_t *pSrc, size_t len);

// Optional IEEE 754 floating point encode/decode
#ifdef FLY_FLOAT
uint8_t       *FlyEncodeFloat      (uint8_t *pDst, size_t maxLen, float val);
const uint8_t *FlyDecodeFloat      (float *pVal, const uint8_t *pSrc, size_t len);
uint8_t       *FlyEncodeFloatLe    (uint8_t *pDst, size_t maxLen, float val);
const uint8_t *FlyDecodeFloatLe    (float *pVal, const uint8_t *pSrc, size_t len);

uint8_t       *FlyEncodeDouble     (uint8_t *pDst, size_t maxLen, double val);
const uint8_t *FlyDecodeDouble     (double *pVal, const uint8_t *pSrc, size_t len);
uint8_t       *FlyEncodeDoubleLe   (uint8_t *pDst, size_t maxLen, double val);
const uint8_t *FlyDecodeDoubleLe   (double *pVal, const uint8_t *pSrc, size_t len);
#endif

#ifdef __cplusplus
  }
#endif

#endif // FLY_DECODE_H
