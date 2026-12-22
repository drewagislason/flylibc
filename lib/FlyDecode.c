/**************************************************************************************************
  FlyDecode.c - General-purpose binary serialization and deserialization
  Copyright (c) 2026 Drew Gislason
  license: MIT <https://mit-license.org>
*///***********************************************************************************************
#include "FlyDecode.h"

/*!
  @defgroup FlyDecode Encodes and decodes native types to and from byte buffers

  General-purpose binary serialization for network protocols, CBOR, and Protobufs.

  Conventions:
  * Big-endian (network byte order) is the default; little-endian functions have the "Le" suffix.
  * Every encode function takes (pDst, maxLen, ...) and returns a pointer immediately past the
    encoded bytes, or NULL if pDst is NULL, maxLen is insufficient, or an argument is invalid.
  * Every decode function takes (pVal, pSrc, len, ...) and returns a pointer immediately past the
    decoded bytes, or NULL if pVal or pSrc is NULL, len is insufficient, or the input is invalid.
  * No unaligned pointer casts, no undefined behavior, and no heap allocations.

  Supported encodings:
  * Fixed-width signed and unsigned integers: 8, 16, 32, and 64 bits (big- and little-endian)
  * Variable byte-length integers: 1 to 8 bytes (big- and little-endian, useful for CBOR)
  * Varints: unsigned LEB128 and signed ZigZag+LEB128 (Google Protobuf compatible)
  * Optional IEEE 754 float and double when FLY_FLOAT is defined
*/

/*-------------------------------------------------------------------------------------------------
  ZigZag encode a signed 64-bit integer to unsigned 64-bit without signed shift UB.
  Maps: 0 -> 0, -1 -> 1, 1 -> 2, -2 -> 3, 2 -> 4, ..., INT64_MIN -> UINT64_MAX.
-------------------------------------------------------------------------------------------------*/
static uint64_t ZigZagEncode(int64_t val)
{
  uint64_t u = (uint64_t)val;
  uint64_t mask = (val < 0) ? ~(uint64_t)0 : (uint64_t)0;
  return (u << 1) ^ mask;
}

/*-------------------------------------------------------------------------------------------------
  ZigZag decode an unsigned 64-bit integer back to signed 64-bit without UB.
-------------------------------------------------------------------------------------------------*/
static int64_t ZigZagDecode(uint64_t zz)
{
  uint64_t u = (zz & 1U) ? ~(zz >> 1) : (zz >> 1);
  return (int64_t)u;
}

/*!-----------------------------------------------------------------------------------------------
  Encode a signed 8-bit integer into pDst.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst
  @param    val       value to encode
  @return   pointer past encoded byte, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeInt8(uint8_t *pDst, size_t maxLen, int8_t val)
{
  if((pDst == NULL) || (maxLen < 1))
    return NULL;
  pDst[0] = (uint8_t)val;
  return pDst + 1;
}

/*!-----------------------------------------------------------------------------------------------
  Decode a signed 8-bit integer from pSrc.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc
  @return   pointer past decoded byte, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeInt8(int8_t *pVal, const uint8_t *pSrc, size_t len)
{
  if((pVal == NULL) || (pSrc == NULL) || (len < 1))
    return NULL;
  *pVal = (int8_t)pSrc[0];
  return pSrc + 1;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an unsigned 8-bit integer into pDst.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst
  @param    val       value to encode
  @return   pointer past encoded byte, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeUint8(uint8_t *pDst, size_t maxLen, uint8_t val)
{
  if((pDst == NULL) || (maxLen < 1))
    return NULL;
  pDst[0] = val;
  return pDst + 1;
}

/*!-----------------------------------------------------------------------------------------------
  Decode an unsigned 8-bit integer from pSrc.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc
  @return   pointer past decoded byte, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeUint8(uint8_t *pVal, const uint8_t *pSrc, size_t len)
{
  if((pVal == NULL) || (pSrc == NULL) || (len < 1))
    return NULL;
  *pVal = pSrc[0];
  return pSrc + 1;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an unsigned 16-bit integer in big-endian (network) byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 2)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeUint16(uint8_t *pDst, size_t maxLen, uint16_t val)
{
  if((pDst == NULL) || (maxLen < 2))
    return NULL;
  pDst[0] = (uint8_t)(val >> 8);
  pDst[1] = (uint8_t)(val & 0xFFU);
  return pDst + 2;
}

/*!-----------------------------------------------------------------------------------------------
  Decode an unsigned 16-bit integer in big-endian (network) byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 2)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeUint16(uint16_t *pVal, const uint8_t *pSrc, size_t len)
{
  if((pVal == NULL) || (pSrc == NULL) || (len < 2))
    return NULL;
  *pVal = (uint16_t)(((uint16_t)pSrc[0] << 8) | (uint16_t)pSrc[1]);
  return pSrc + 2;
}

/*!-----------------------------------------------------------------------------------------------
  Encode a signed 16-bit integer in big-endian (network) byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 2)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeInt16(uint8_t *pDst, size_t maxLen, int16_t val)
{
  return FlyEncodeUint16(pDst, maxLen, (uint16_t)val);
}

/*!-----------------------------------------------------------------------------------------------
  Decode a signed 16-bit integer in big-endian (network) byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 2)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeInt16(int16_t *pVal, const uint8_t *pSrc, size_t len)
{
  uint16_t        u = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUint16(&u, pSrc, len);
  if(pNext == NULL)
    return NULL;
  *pVal = (int16_t)u;
  return pNext;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an unsigned 32-bit integer in big-endian (network) byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 4)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeUint32(uint8_t *pDst, size_t maxLen, uint32_t val)
{
  if((pDst == NULL) || (maxLen < 4))
    return NULL;
  pDst[0] = (uint8_t)(val >> 24);
  pDst[1] = (uint8_t)((val >> 16) & 0xFFU);
  pDst[2] = (uint8_t)((val >> 8) & 0xFFU);
  pDst[3] = (uint8_t)(val & 0xFFU);
  return pDst + 4;
}

/*!-----------------------------------------------------------------------------------------------
  Decode an unsigned 32-bit integer in big-endian (network) byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 4)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeUint32(uint32_t *pVal, const uint8_t *pSrc, size_t len)
{
  if((pVal == NULL) || (pSrc == NULL) || (len < 4))
    return NULL;
  *pVal = ((uint32_t)pSrc[0] << 24) |
          ((uint32_t)pSrc[1] << 16) |
          ((uint32_t)pSrc[2] << 8)  |
          (uint32_t)pSrc[3];
  return pSrc + 4;
}

/*!-----------------------------------------------------------------------------------------------
  Encode a signed 32-bit integer in big-endian (network) byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 4)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeInt32(uint8_t *pDst, size_t maxLen, int32_t val)
{
  return FlyEncodeUint32(pDst, maxLen, (uint32_t)val);
}

/*!-----------------------------------------------------------------------------------------------
  Decode a signed 32-bit integer in big-endian (network) byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 4)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeInt32(int32_t *pVal, const uint8_t *pSrc, size_t len)
{
  uint32_t        u = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUint32(&u, pSrc, len);
  if(pNext == NULL)
    return NULL;
  *pVal = (int32_t)u;
  return pNext;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an unsigned 64-bit integer in big-endian (network) byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 8)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeUint64(uint8_t *pDst, size_t maxLen, uint64_t val)
{
  if((pDst == NULL) || (maxLen < 8))
    return NULL;
  pDst[0] = (uint8_t)(val >> 56);
  pDst[1] = (uint8_t)((val >> 48) & 0xFFU);
  pDst[2] = (uint8_t)((val >> 40) & 0xFFU);
  pDst[3] = (uint8_t)((val >> 32) & 0xFFU);
  pDst[4] = (uint8_t)((val >> 24) & 0xFFU);
  pDst[5] = (uint8_t)((val >> 16) & 0xFFU);
  pDst[6] = (uint8_t)((val >> 8) & 0xFFU);
  pDst[7] = (uint8_t)(val & 0xFFU);
  return pDst + 8;
}

/*!-----------------------------------------------------------------------------------------------
  Decode an unsigned 64-bit integer in big-endian (network) byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 8)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeUint64(uint64_t *pVal, const uint8_t *pSrc, size_t len)
{
  if((pVal == NULL) || (pSrc == NULL) || (len < 8))
    return NULL;
  *pVal = ((uint64_t)pSrc[0] << 56) |
          ((uint64_t)pSrc[1] << 48) |
          ((uint64_t)pSrc[2] << 40) |
          ((uint64_t)pSrc[3] << 32) |
          ((uint64_t)pSrc[4] << 24) |
          ((uint64_t)pSrc[5] << 16) |
          ((uint64_t)pSrc[6] << 8)  |
          (uint64_t)pSrc[7];
  return pSrc + 8;
}

/*!-----------------------------------------------------------------------------------------------
  Encode a signed 64-bit integer in big-endian (network) byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 8)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeInt64(uint8_t *pDst, size_t maxLen, int64_t val)
{
  return FlyEncodeUint64(pDst, maxLen, (uint64_t)val);
}

/*!-----------------------------------------------------------------------------------------------
  Decode a signed 64-bit integer in big-endian (network) byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 8)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeInt64(int64_t *pVal, const uint8_t *pSrc, size_t len)
{
  uint64_t        u = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUint64(&u, pSrc, len);
  if(pNext == NULL)
    return NULL;
  *pVal = (int64_t)u;
  return pNext;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an unsigned 16-bit integer in little-endian byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 2)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeUint16Le(uint8_t *pDst, size_t maxLen, uint16_t val)
{
  if((pDst == NULL) || (maxLen < 2))
    return NULL;
  pDst[0] = (uint8_t)(val & 0xFFU);
  pDst[1] = (uint8_t)(val >> 8);
  return pDst + 2;
}

/*!-----------------------------------------------------------------------------------------------
  Decode an unsigned 16-bit integer in little-endian byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 2)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeUint16Le(uint16_t *pVal, const uint8_t *pSrc, size_t len)
{
  if((pVal == NULL) || (pSrc == NULL) || (len < 2))
    return NULL;
  *pVal = (uint16_t)((uint16_t)pSrc[0] | ((uint16_t)pSrc[1] << 8));
  return pSrc + 2;
}

/*!-----------------------------------------------------------------------------------------------
  Encode a signed 16-bit integer in little-endian byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 2)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeInt16Le(uint8_t *pDst, size_t maxLen, int16_t val)
{
  return FlyEncodeUint16Le(pDst, maxLen, (uint16_t)val);
}

/*!-----------------------------------------------------------------------------------------------
  Decode a signed 16-bit integer in little-endian byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 2)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeInt16Le(int16_t *pVal, const uint8_t *pSrc, size_t len)
{
  uint16_t        u = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUint16Le(&u, pSrc, len);
  if(pNext == NULL)
    return NULL;
  *pVal = (int16_t)u;
  return pNext;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an unsigned 32-bit integer in little-endian byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 4)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeUint32Le(uint8_t *pDst, size_t maxLen, uint32_t val)
{
  if((pDst == NULL) || (maxLen < 4))
    return NULL;
  pDst[0] = (uint8_t)(val & 0xFFU);
  pDst[1] = (uint8_t)((val >> 8) & 0xFFU);
  pDst[2] = (uint8_t)((val >> 16) & 0xFFU);
  pDst[3] = (uint8_t)(val >> 24);
  return pDst + 4;
}

/*!-----------------------------------------------------------------------------------------------
  Decode an unsigned 32-bit integer in little-endian byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 4)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeUint32Le(uint32_t *pVal, const uint8_t *pSrc, size_t len)
{
  if((pVal == NULL) || (pSrc == NULL) || (len < 4))
    return NULL;
  *pVal = (uint32_t)pSrc[0]         |
          ((uint32_t)pSrc[1] << 8)  |
          ((uint32_t)pSrc[2] << 16) |
          ((uint32_t)pSrc[3] << 24);
  return pSrc + 4;
}

/*!-----------------------------------------------------------------------------------------------
  Encode a signed 32-bit integer in little-endian byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 4)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeInt32Le(uint8_t *pDst, size_t maxLen, int32_t val)
{
  return FlyEncodeUint32Le(pDst, maxLen, (uint32_t)val);
}

/*!-----------------------------------------------------------------------------------------------
  Decode a signed 32-bit integer in little-endian byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 4)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeInt32Le(int32_t *pVal, const uint8_t *pSrc, size_t len)
{
  uint32_t        u = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUint32Le(&u, pSrc, len);
  if(pNext == NULL)
    return NULL;
  *pVal = (int32_t)u;
  return pNext;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an unsigned 64-bit integer in little-endian byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 8)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeUint64Le(uint8_t *pDst, size_t maxLen, uint64_t val)
{
  if((pDst == NULL) || (maxLen < 8))
    return NULL;
  pDst[0] = (uint8_t)(val & 0xFFU);
  pDst[1] = (uint8_t)((val >> 8) & 0xFFU);
  pDst[2] = (uint8_t)((val >> 16) & 0xFFU);
  pDst[3] = (uint8_t)((val >> 24) & 0xFFU);
  pDst[4] = (uint8_t)((val >> 32) & 0xFFU);
  pDst[5] = (uint8_t)((val >> 40) & 0xFFU);
  pDst[6] = (uint8_t)((val >> 48) & 0xFFU);
  pDst[7] = (uint8_t)(val >> 56);
  return pDst + 8;
}

/*!-----------------------------------------------------------------------------------------------
  Decode an unsigned 64-bit integer in little-endian byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 8)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeUint64Le(uint64_t *pVal, const uint8_t *pSrc, size_t len)
{
  if((pVal == NULL) || (pSrc == NULL) || (len < 8))
    return NULL;
  *pVal = (uint64_t)pSrc[0]         |
          ((uint64_t)pSrc[1] << 8)  |
          ((uint64_t)pSrc[2] << 16) |
          ((uint64_t)pSrc[3] << 24) |
          ((uint64_t)pSrc[4] << 32) |
          ((uint64_t)pSrc[5] << 40) |
          ((uint64_t)pSrc[6] << 48) |
          ((uint64_t)pSrc[7] << 56);
  return pSrc + 8;
}

/*!-----------------------------------------------------------------------------------------------
  Encode a signed 64-bit integer in little-endian byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 8)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeInt64Le(uint8_t *pDst, size_t maxLen, int64_t val)
{
  return FlyEncodeUint64Le(pDst, maxLen, (uint64_t)val);
}

/*!-----------------------------------------------------------------------------------------------
  Decode a signed 64-bit integer in little-endian byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 8)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeInt64Le(int64_t *pVal, const uint8_t *pSrc, size_t len)
{
  uint64_t        u = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUint64Le(&u, pSrc, len);
  if(pNext == NULL)
    return NULL;
  *pVal = (int64_t)u;
  return pNext;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an unsigned integer using exactly nBytes (1..8) in big-endian byte order.

  Useful for protocols such as CBOR that encode unsigned integers in 1, 2, 4, or 8 bytes, or
  protocols with 3-byte / 5-byte / 6-byte integer fields. Fails if val does not fit in nBytes.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= nBytes)
  @param    val       unsigned value to encode
  @param    nBytes    number of bytes to write (1..8)
  @return   pointer past encoded bytes, or NULL on error or overflow
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeUintN(uint8_t *pDst, size_t maxLen, uint64_t val, unsigned nBytes)
{
  unsigned i;

  if((pDst == NULL) || (nBytes < 1) || (nBytes > 8) || (maxLen < nBytes))
    return NULL;
  if((nBytes < 8) && ((val >> (nBytes * 8)) != 0))
    return NULL;

  for(i = 0; i < nBytes; ++i)
    pDst[i] = (uint8_t)((val >> ((nBytes - 1 - i) * 8)) & 0xFFU);

  return pDst + nBytes;
}

/*!-----------------------------------------------------------------------------------------------
  Decode an unsigned integer of exactly nBytes (1..8) in big-endian byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= nBytes)
  @param    nBytes    number of bytes to read (1..8)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeUintN(uint64_t *pVal, const uint8_t *pSrc, size_t len, unsigned nBytes)
{
  uint64_t  v = 0;
  unsigned  i;

  if((pVal == NULL) || (pSrc == NULL) || (nBytes < 1) || (nBytes > 8) || (len < nBytes))
    return NULL;

  for(i = 0; i < nBytes; ++i)
    v = (v << 8) | (uint64_t)pSrc[i];

  *pVal = v;
  return pSrc + nBytes;
}

/*!-----------------------------------------------------------------------------------------------
  Encode a two's-complement signed integer using exactly nBytes (1..8) in big-endian byte order.

  Fails if val does not fit in a signed nBytes-byte integer.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= nBytes)
  @param    val       signed value to encode
  @param    nBytes    number of bytes to write (1..8)
  @return   pointer past encoded bytes, or NULL on error or range overflow
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeIntN(uint8_t *pDst, size_t maxLen, int64_t val, unsigned nBytes)
{
  uint64_t  u;
  unsigned  i;

  if((pDst == NULL) || (nBytes < 1) || (nBytes > 8) || (maxLen < nBytes))
    return NULL;

  if(nBytes < 8)
  {
    int64_t maxVal = (int64_t)(((uint64_t)1 << (nBytes * 8 - 1)) - 1);
    int64_t minVal = -maxVal - 1;
    if((val < minVal) || (val > maxVal))
      return NULL;
  }

  u = (uint64_t)val;
  for(i = 0; i < nBytes; ++i)
    pDst[i] = (uint8_t)((u >> ((nBytes - 1 - i) * 8)) & 0xFFU);

  return pDst + nBytes;
}

/*!-----------------------------------------------------------------------------------------------
  Decode a two's-complement signed integer of exactly nBytes (1..8) in big-endian byte order,
  sign-extending to int64_t.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= nBytes)
  @param    nBytes    number of bytes to read (1..8)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeIntN(int64_t *pVal, const uint8_t *pSrc, size_t len, unsigned nBytes)
{
  uint64_t        u = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUintN(&u, pSrc, len, nBytes);
  if(pNext == NULL)
    return NULL;

  if(nBytes < 8)
  {
    uint64_t signBit = (uint64_t)1 << (nBytes * 8 - 1);
    if(u & signBit)
      u |= ~(signBit - 1);
  }

  *pVal = (int64_t)u;
  return pNext;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an unsigned integer using exactly nBytes (1..8) in little-endian byte order.

  Fails if val does not fit in nBytes.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= nBytes)
  @param    val       unsigned value to encode
  @param    nBytes    number of bytes to write (1..8)
  @return   pointer past encoded bytes, or NULL on error or overflow
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeUintNLe(uint8_t *pDst, size_t maxLen, uint64_t val, unsigned nBytes)
{
  unsigned i;

  if((pDst == NULL) || (nBytes < 1) || (nBytes > 8) || (maxLen < nBytes))
    return NULL;
  if((nBytes < 8) && ((val >> (nBytes * 8)) != 0))
    return NULL;

  for(i = 0; i < nBytes; ++i)
    pDst[i] = (uint8_t)((val >> (i * 8)) & 0xFFU);

  return pDst + nBytes;
}

/*!-----------------------------------------------------------------------------------------------
  Decode an unsigned integer of exactly nBytes (1..8) in little-endian byte order.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= nBytes)
  @param    nBytes    number of bytes to read (1..8)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeUintNLe(uint64_t *pVal, const uint8_t *pSrc, size_t len, unsigned nBytes)
{
  uint64_t  v = 0;
  unsigned  i;

  if((pVal == NULL) || (pSrc == NULL) || (nBytes < 1) || (nBytes > 8) || (len < nBytes))
    return NULL;

  for(i = 0; i < nBytes; ++i)
    v |= ((uint64_t)pSrc[i] << (i * 8));

  *pVal = v;
  return pSrc + nBytes;
}

/*!-----------------------------------------------------------------------------------------------
  Encode a two's-complement signed integer using exactly nBytes (1..8) in little-endian byte order.

  Fails if val does not fit in a signed nBytes-byte integer.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= nBytes)
  @param    val       signed value to encode
  @param    nBytes    number of bytes to write (1..8)
  @return   pointer past encoded bytes, or NULL on error or range overflow
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeIntNLe(uint8_t *pDst, size_t maxLen, int64_t val, unsigned nBytes)
{
  uint64_t  u;
  unsigned  i;

  if((pDst == NULL) || (nBytes < 1) || (nBytes > 8) || (maxLen < nBytes))
    return NULL;

  if(nBytes < 8)
  {
    int64_t maxVal = (int64_t)(((uint64_t)1 << (nBytes * 8 - 1)) - 1);
    int64_t minVal = -maxVal - 1;
    if((val < minVal) || (val > maxVal))
      return NULL;
  }

  u = (uint64_t)val;
  for(i = 0; i < nBytes; ++i)
    pDst[i] = (uint8_t)((u >> (i * 8)) & 0xFFU);

  return pDst + nBytes;
}

/*!-----------------------------------------------------------------------------------------------
  Decode a two's-complement signed integer of exactly nBytes (1..8) in little-endian byte order,
  sign-extending to int64_t.

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= nBytes)
  @param    nBytes    number of bytes to read (1..8)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeIntNLe(int64_t *pVal, const uint8_t *pSrc, size_t len, unsigned nBytes)
{
  uint64_t        u = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUintNLe(&u, pSrc, len, nBytes);
  if(pNext == NULL)
    return NULL;

  if(nBytes < 8)
  {
    uint64_t signBit = (uint64_t)1 << (nBytes * 8 - 1);
    if(u & signBit)
      u |= ~(signBit - 1);
  }

  *pVal = (int64_t)u;
  return pNext;
}

/*!-----------------------------------------------------------------------------------------------
  Return the number of bytes required to encode val as an unsigned LEB128 varint (1..10).

  @param    val       unsigned 64-bit value
  @return   encoded byte length (1..FLY_DECODE_VARINT_MAX)
*///-----------------------------------------------------------------------------------------------
size_t FlyEncodeVarUintLen(uint64_t val)
{
  size_t n = 1;
  while(val >= 0x80U)
  {
    val >>= 7;
    n++;
  }
  return n;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an unsigned 64-bit integer as an LEB128 varint (7 bits per byte, MSB continuation bit).

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (up to FLY_DECODE_VARINT_MAX)
  @param    val       value to encode
  @return   pointer past encoded bytes, or NULL if pDst is NULL or maxLen is insufficient
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeVarUint(uint8_t *pDst, size_t maxLen, uint64_t val)
{
  size_t i = 0;

  if(pDst == NULL)
    return NULL;

  do
  {
    uint8_t byte;
    if(i >= maxLen)
      return NULL;
    byte = (uint8_t)(val & 0x7FU);
    val >>= 7;
    if(val != 0)
      byte |= 0x80U;
    pDst[i++] = byte;
  } while(val != 0);

  return pDst + i;
}

/*!-----------------------------------------------------------------------------------------------
  Decode an unsigned 64-bit LEB128 varint.

  Rejects truncated inputs and varints that overflow 64 bits (more than 10 bytes or 10th byte > 1).

  @param    pVal      receives decoded value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc
  @return   pointer past decoded bytes, or NULL on error / truncation / overflow
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeVarUint(uint64_t *pVal, const uint8_t *pSrc, size_t len)
{
  uint64_t  v = 0;
  unsigned  shift = 0;
  size_t    i;

  if((pVal == NULL) || (pSrc == NULL) || (len == 0))
    return NULL;

  for(i = 0; i < len; ++i)
  {
    uint8_t byte = pSrc[i];
    if((i == 9) && (byte > 1))
      return NULL;
    v |= ((uint64_t)(byte & 0x7FU) << shift);
    if((byte & 0x80U) == 0)
    {
      *pVal = v;
      return pSrc + i + 1;
    }
    shift += 7;
    if(shift >= 64)
      return NULL;
  }

  // Reached end of buffer while continuation bit was still set
  return NULL;
}

/*!-----------------------------------------------------------------------------------------------
  Return the number of bytes required to encode val as a signed ZigZag+LEB128 varint (1..10).

  @param    val       signed 64-bit value
  @return   encoded byte length (1..FLY_DECODE_VARINT_MAX)
*///-----------------------------------------------------------------------------------------------
size_t FlyEncodeVarIntLen(int64_t val)
{
  return FlyEncodeVarUintLen(ZigZagEncode(val));
}

/*!-----------------------------------------------------------------------------------------------
  Encode a signed 64-bit integer as a ZigZag+LEB128 varint (Google Protobuf sint64 format).

  Small negative and positive values both encode compactly: 0 -> 0x00, -1 -> 0x01, 1 -> 0x02,
  -2 -> 0x03, 2 -> 0x04, etc.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (up to FLY_DECODE_VARINT_MAX)
  @param    val       signed value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeVarInt(uint8_t *pDst, size_t maxLen, int64_t val)
{
  return FlyEncodeVarUint(pDst, maxLen, ZigZagEncode(val));
}

/*!-----------------------------------------------------------------------------------------------
  Decode a signed 64-bit ZigZag+LEB128 varint (Google Protobuf sint64 format).

  @param    pVal      receives decoded signed value
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc
  @return   pointer past decoded bytes, or NULL on error / truncation / overflow
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeVarInt(int64_t *pVal, const uint8_t *pSrc, size_t len)
{
  uint64_t        zz = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeVarUint(&zz, pSrc, len);
  if(pNext == NULL)
    return NULL;
  *pVal = ZigZagDecode(zz);
  return pNext;
}

#ifdef FLY_FLOAT
/*!-----------------------------------------------------------------------------------------------
  Encode an IEEE 754 32-bit float in big-endian byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 4)
  @param    val       float value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeFloat(uint8_t *pDst, size_t maxLen, float val)
{
  uint32_t bits;
  memcpy(&bits, &val, sizeof(bits));
  return FlyEncodeUint32(pDst, maxLen, bits);
}

/*!-----------------------------------------------------------------------------------------------
  Decode an IEEE 754 32-bit float in big-endian byte order.

  @param    pVal      receives decoded float
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 4)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeFloat(float *pVal, const uint8_t *pSrc, size_t len)
{
  uint32_t        bits = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUint32(&bits, pSrc, len);
  if(pNext == NULL)
    return NULL;
  memcpy(pVal, &bits, sizeof(*pVal));
  return pNext;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an IEEE 754 32-bit float in little-endian byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 4)
  @param    val       float value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeFloatLe(uint8_t *pDst, size_t maxLen, float val)
{
  uint32_t bits;
  memcpy(&bits, &val, sizeof(bits));
  return FlyEncodeUint32Le(pDst, maxLen, bits);
}

/*!-----------------------------------------------------------------------------------------------
  Decode an IEEE 754 32-bit float in little-endian byte order.

  @param    pVal      receives decoded float
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 4)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeFloatLe(float *pVal, const uint8_t *pSrc, size_t len)
{
  uint32_t        bits = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUint32Le(&bits, pSrc, len);
  if(pNext == NULL)
    return NULL;
  memcpy(pVal, &bits, sizeof(*pVal));
  return pNext;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an IEEE 754 64-bit double in big-endian byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 8)
  @param    val       double value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeDouble(uint8_t *pDst, size_t maxLen, double val)
{
  uint64_t bits;
  memcpy(&bits, &val, sizeof(bits));
  return FlyEncodeUint64(pDst, maxLen, bits);
}

/*!-----------------------------------------------------------------------------------------------
  Decode an IEEE 754 64-bit double in big-endian byte order.

  @param    pVal      receives decoded double
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 8)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeDouble(double *pVal, const uint8_t *pSrc, size_t len)
{
  uint64_t        bits = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUint64(&bits, pSrc, len);
  if(pNext == NULL)
    return NULL;
  memcpy(pVal, &bits, sizeof(*pVal));
  return pNext;
}

/*!-----------------------------------------------------------------------------------------------
  Encode an IEEE 754 64-bit double in little-endian byte order.

  @param    pDst      destination buffer
  @param    maxLen    maximum bytes available in pDst (must be >= 8)
  @param    val       double value to encode
  @return   pointer past encoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
uint8_t *FlyEncodeDoubleLe(uint8_t *pDst, size_t maxLen, double val)
{
  uint64_t bits;
  memcpy(&bits, &val, sizeof(bits));
  return FlyEncodeUint64Le(pDst, maxLen, bits);
}

/*!-----------------------------------------------------------------------------------------------
  Decode an IEEE 754 64-bit double in little-endian byte order.

  @param    pVal      receives decoded double
  @param    pSrc      source buffer
  @param    len       number of bytes available in pSrc (must be >= 8)
  @return   pointer past decoded bytes, or NULL on error
*///-----------------------------------------------------------------------------------------------
const uint8_t *FlyDecodeDoubleLe(double *pVal, const uint8_t *pSrc, size_t len)
{
  uint64_t        bits = 0;
  const uint8_t  *pNext;

  if(pVal == NULL)
    return NULL;
  pNext = FlyDecodeUint64Le(&bits, pSrc, len);
  if(pNext == NULL)
    return NULL;
  memcpy(pVal, &bits, sizeof(*pVal));
  return pNext;
}
#endif // FLY_FLOAT
