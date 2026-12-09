/**************************************************************************************************
  FlyCbor.h
  Copyright 2024 Drew Gislason
  license: MIT <https://mit-license.org>
**************************************************************************************************/

#ifndef FLY_CBOR_H
#define FLY_CBOR_H
#include "Fly.h"

// allows source to be compiled with gcc or g++ compilers
#ifdef __cplusplus
  extern "C" {
#endif

// floating point is optional (code size). Only adds FlyCborGetFloat() and FlyCborPutFloat()
#ifndef FLYCBOR_CFG_FLOAT
  #define FLYCBOR_CFG_FLOAT    0
#endif

// encode: max nested arrays/maps is FLYCBOR_MAX_LEVEL - 1. decode: FlyCborSkip() and
// FlyCborIsCbor() fail if non-empty arrays/maps are nested deeper than FLYCBOR_MAX_LEVEL
#ifndef FLYCBOR_MAX_LEVEL
  #define FLYCBOR_MAX_LEVEL   12
#endif

/* CBOR major types (RFC 8949) */
typedef enum
{
  FLYCBOR_UINT    = 0,  /* major type 0 */
  FLYCBOR_NINT    = 1,  /* major type 1 (negative int) */
  FLYCBOR_BYTES   = 2,  /* major type 2 */
  FLYCBOR_TEXT    = 3,  /* major type 3 */
  FLYCBOR_ARRAY   = 4,  /* major type 4 */
  FLYCBOR_MAP     = 5,  /* major type 5 */
  FLYCBOR_TAG     = 6,  /* major type 6 */
  FLYCBOR_SIMPLE  = 7,  /* major type 7 (bool, null, float, etc.) */
  FLYCBOR_INVALID
} flyCborType_t;

// common simple values (major type 7)
#define FLYCBOR_SIMPLE_FALSE      20
#define FLYCBOR_SIMPLE_TRUE       21
#define FLYCBOR_SIMPLE_NULL       22
#define FLYCBOR_SIMPLE_UNDEFINED  23

// encoder state, one per level: offset of array/map header and # of items so far
typedef struct
{
  size_t          hdrOff;
  size_t          count;
  flyCborType_t   type;
} flyCborLevel_t;

// encoder state. Fully defined so it can live on the stack (see FlyCborInit()). Treat as opaque.
typedef struct flyCbor_s
{
  unsigned        sanchk;
  bool_t          fAlloc;     // TRUE if from FlyCborNew()
  bool_t          fError;     // overflow or other unrecoverable encode error
  uint8_t        *pDst;       // NULL means size-only
  size_t          maxSize;
  size_t          len;
  unsigned        level;
  flyCborLevel_t  aLevel[FLYCBOR_MAX_LEVEL];
} flyCbor_t;

typedef void * hFlyCbor_t;

/* Decode: no heap, no globals, reentrant. pConsumed may be NULL */
bool_t          FlyCborIsCbor       (const uint8_t *pCbor, size_t len);
flyCborType_t   FlyCborGetType      (const uint8_t *pCbor, size_t len);
bool_t          FlyCborGetUint      (const uint8_t *pCbor, size_t len, uint64_t *pValue, size_t *pConsumed);
bool_t          FlyCborGetNint      (const uint8_t *pCbor, size_t len, int64_t  *pValue, size_t *pConsumed);
bool_t          FlyCborGetBytes     (const uint8_t *pCbor, size_t len, const uint8_t **ppData, size_t *pDataLen, size_t *pConsumed);
bool_t          FlyCborGetText      (const uint8_t *pCbor, size_t len, const uint8_t **ppData, size_t *pDataLen, size_t *pConsumed);
bool_t          FlyCborGetCount     (const uint8_t *pCbor, size_t len, size_t *pCount, size_t *pConsumed);
bool_t          FlyCborGetTag       (const uint8_t *pCbor, size_t len, uint64_t *pTag, size_t *pConsumed);
bool_t          FlyCborGetSimple    (const uint8_t *pCbor, size_t len, uint8_t *pSimple, size_t *pConsumed);
bool_t          FlyCborGetBool      (const uint8_t *pCbor, size_t len, bool_t *pValue, size_t *pConsumed);
bool_t          FlyCborIsNull       (const uint8_t *pCbor, size_t len);
#if FLYCBOR_CFG_FLOAT
bool_t          FlyCborGetFloat     (const uint8_t *pCbor, size_t len, double *pValue, size_t *pConsumed);
#endif
bool_t          FlyCborSkip         (const uint8_t *pCbor, size_t len, size_t *pConsumed);

/* Encode */
hFlyCbor_t      FlyCborNew          (uint8_t *pDst, size_t maxSize);
bool_t          FlyCborInit         (flyCbor_t *pCbor, uint8_t *pDst, size_t maxSize);
bool_t          FlyCborIsHandle     (hFlyCbor_t hCbor);
void            FlyCborFree         (hFlyCbor_t hCbor);
size_t          FlyCborLen          (hFlyCbor_t hCbor);
size_t          FlyCborPutUint      (hFlyCbor_t hCbor, uint64_t value);
size_t          FlyCborPutNint      (hFlyCbor_t hCbor, int64_t  value);
size_t          FlyCborPutBytes     (hFlyCbor_t hCbor, const uint8_t *pData, size_t len);
size_t          FlyCborPutText      (hFlyCbor_t hCbor, const uint8_t *pData, size_t len);
size_t          FlyCborPutBool      (hFlyCbor_t hCbor, bool_t value);
size_t          FlyCborPutNull      (hFlyCbor_t hCbor);
size_t          FlyCborPutSimple    (hFlyCbor_t hCbor, uint8_t simple);
size_t          FlyCborPutTag       (hFlyCbor_t hCbor, uint64_t tag);
#if FLYCBOR_CFG_FLOAT
size_t          FlyCborPutFloat     (hFlyCbor_t hCbor, double value);
#endif
size_t          FlyCborPutBegin     (hFlyCbor_t hCbor, flyCborType_t type);
size_t          FlyCborPutEnd       (hFlyCbor_t hCbor, flyCborType_t type);
size_t          FlyCborPutKey       (hFlyCbor_t hCbor, const char *szKey);

#ifdef __cplusplus
  }
#endif

#endif // FLY_CBOR_H
