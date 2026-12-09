/**************************************************************************************************
  FlyCbor.c - Encode and decode CBOR (RFC 8949)
  Copyright 2024 Drew Gislason
  license: <https://mit-license.org>
**************************************************************************************************/

/*!
  @defgroup FlyCbor   A small API for encoding and decoding CBOR, suitable for embedded systems

  CBOR (Concise Binary Object Representation, RFC 8949) is a binary data format similar to JSON
  in its data model, but smaller and faster to parse. See <https://cbor.io>.

  Key Features

  * Decode is stateless: every FlyCborGet...() works on (pCbor, len). No heap, no globals,
    reentrant and thread safe. Bytes and text are returned as pointers into the caller's buffer
  * Encode works into a caller supplied buffer, never writes past maxSize
  * Encoder state can live on the stack (FlyCborInit()) or the heap (FlyCborNew())
  * Encoder can compute size only (pDst NULL), which is exactly the buffer size needed
  * Always outputs preferred (shortest) serialization, including definite array/map headers
  * No recursion. FlyCborSkip() walks nested arrays/maps with a small fixed stack
  * Self-contained: only Fly.h, FlyMem.h, FlyCbor.h, FlyCbor.c and some standard C library calls
  * Optionally supports floats (off by default), see FLYCBOR_CFG_FLOAT. No libm needed

  Limitations (subset of CBOR)

  * Indefinite length items (additional info 31) and "break" are rejected on decode, never
    encoded
  * Negative integers must fit in an int64_t (-1 to INT64_MIN) for FlyCborGetNint()
  * Tags are not interpreted. FlyCborGetTag() returns the tag number and the caller decodes the
    tagged item that follows
  * Nesting depth is limited by FLYCBOR_MAX_LEVEL (both encode and decode)
  * Text is checked for valid UTF-8 by FlyCborGetText(), FlyCborPutText() and FlyCborPutKey(),
    but not by FlyCborSkip() or FlyCborIsCbor()

  Encoding arrays and maps

  CBOR definite arrays and maps have the item count in the header, but like FlyJson, you don't
  need to know the count ahead of time. FlyCborPutBegin() writes a 1-byte header and
  FlyCborPutEnd() fills in the count, growing the header if there are more than 23 items. So the
  sum of all FlyCborPut...() return values is always the encoded size, same as FlyCborLen().

  @example  FlyCborPut

  ```c
  #include "FlyCbor.h"

  // encodes {"a": 1, "b": [true, null]} as a2 61 61 01 61 62 82 f5 f6
  size_t MyEncode(uint8_t *pBuf, size_t size)
  {
    flyCbor_t   cbor;   // on the stack, no heap

    FlyCborInit(&cbor, pBuf, size);
    FlyCborPutBegin(&cbor, FLYCBOR_MAP);
    FlyCborPutKey(&cbor, "a");
    FlyCborPutUint(&cbor, 1);
    FlyCborPutKey(&cbor, "b");
    FlyCborPutBegin(&cbor, FLYCBOR_ARRAY);
    FlyCborPutBool(&cbor, TRUE);
    FlyCborPutNull(&cbor);
    FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);
    FlyCborPutEnd(&cbor, FLYCBOR_MAP);
    return FlyCborLen(&cbor);   // 0 if it didn't fit
  }
  ```
*/
#include "Fly.h"
#include "FlyMem.h"
#include "FlyCbor.h"

#define FLYCBOR_SANCHK    7503

// additional info values (low 5 bits of initial byte)
#define CBOR_AI_U8        24
#define CBOR_AI_U16       25
#define CBOR_AI_U32       26
#define CBOR_AI_U64       27
#define CBOR_AI_INDEF     31
#define CBOR_HDR_MAX      9     // 1 byte initial + 8 byte argument

// a decoded item head
typedef struct
{
  unsigned    major;    // 0-7
  unsigned    ai;       // additional info 0-27
  uint64_t    arg;      // the argument (value, length, count, tag, simple or raw float bits)
  size_t      hdrLen;   // 1, 2, 3, 5 or 9
} cborHead_t;

/*-------------------------------------------------------------------------------------------------
  Decode the head (initial byte + argument) of a CBOR item. Well-formed heads only.

  Rejects: truncated, additional info 28-30, indefinite (31), simple value 0-31 in 2-byte form.
  Accepts non-shortest integer arguments (well-formed per RFC 8949).
-------------------------------------------------------------------------------------------------*/
static bool_t CborHead(const uint8_t *pCbor, size_t len, cborHead_t *pHead)
{
  unsigned  nBytes;
  unsigned  i;

  if(pCbor == NULL || len < 1)
    return FALSE;

  pHead->major  = pCbor[0] >> 5;
  pHead->ai     = pCbor[0] & 0x1f;
  pHead->arg    = pHead->ai;
  pHead->hdrLen = 1;

  if(pHead->ai >= 28)
    return FALSE;
  if(pHead->ai >= CBOR_AI_U8)
  {
    nBytes = 1U << (pHead->ai - CBOR_AI_U8);
    if(len < 1 + (size_t)nBytes)
      return FALSE;
    pHead->arg = 0;
    for(i = 1; i <= nBytes; ++i)
      pHead->arg = (pHead->arg << 8) | pCbor[i];
    pHead->hdrLen = 1 + nBytes;

    // simple values 0-31 must use 1-byte form (RFC 8949 3.3)
    if(pHead->major == FLYCBOR_SIMPLE && pHead->ai == CBOR_AI_U8 && pHead->arg < 32)
      return FALSE;
  }

  return TRUE;
}

/*-------------------------------------------------------------------------------------------------
  Length of the shortest head for this argument: 1, 2, 3, 5 or 9
-------------------------------------------------------------------------------------------------*/
static size_t CborHeadLen(uint64_t arg)
{
  size_t  len;

  if(arg < 24)
    len = 1;
  else if(arg <= 0xffU)
    len = 2;
  else if(arg <= 0xffffU)
    len = 3;
  else if(arg <= 0xffffffffUL)
    len = 5;
  else
    len = 9;

  return len;
}

/*-------------------------------------------------------------------------------------------------
  Encode the shortest head into pHead (at least CBOR_HDR_MAX bytes). Returns length 1-9.
-------------------------------------------------------------------------------------------------*/
static size_t CborHeadMake(uint8_t *pHead, unsigned major, uint64_t arg)
{
  size_t    len = CborHeadLen(arg);
  size_t    i;
  uint8_t   ai;

  if(len == 1)
    ai = (uint8_t)arg;
  else if(len == 2)
    ai = CBOR_AI_U8;
  else if(len == 3)
    ai = CBOR_AI_U16;
  else if(len == 5)
    ai = CBOR_AI_U32;
  else
    ai = CBOR_AI_U64;

  pHead[0] = (uint8_t)((major << 5) | ai);
  for(i = len - 1; i >= 1; --i)
  {
    pHead[i] = (uint8_t)(arg & 0xff);
    arg >>= 8;
  }

  return len;
}

/*-------------------------------------------------------------------------------------------------
  Strict UTF-8 check (RFC 3629) of exactly len bytes. Rejects overlong forms, surrogates
  (U+D800-U+DFFF), code points above U+10FFFF and truncated sequences. Never reads past len.
-------------------------------------------------------------------------------------------------*/
static bool_t CborIsUtf8(const uint8_t *p, size_t len)
{
  size_t    i = 0;
  size_t    n;
  size_t    j;
  uint32_t  cp;
  uint32_t  min;
  uint8_t   c;

  while(i < len)
  {
    c = p[i];
    if(c < 0x80)
    {
      ++i;
      continue;
    }
    else if((c & 0xe0) == 0xc0)
    {
      n = 1;  cp = c & 0x1f;  min = 0x80;
    }
    else if((c & 0xf0) == 0xe0)
    {
      n = 2;  cp = c & 0x0f;  min = 0x800;
    }
    else if((c & 0xf8) == 0xf0)
    {
      n = 3;  cp = c & 0x07;  min = 0x10000;
    }
    else
      return FALSE;

    if(n > len - i - 1)
      return FALSE;
    for(j = 1; j <= n; ++j)
    {
      c = p[i + j];
      if((c & 0xc0) != 0x80)
        return FALSE;
      cp = (cp << 6) | (c & 0x3f);
    }
    if(cp < min || cp > 0x10ffffUL || (cp >= 0xd800 && cp <= 0xdfff))
      return FALSE;
    i += 1 + n;
  }

  return TRUE;
}

/*-------------------------------------------------------------------------------------------------
  Common code for bytes (major 2) and text (major 3)
-------------------------------------------------------------------------------------------------*/
static bool_t CborGetStr(const uint8_t *pCbor, size_t len, unsigned major, const uint8_t **ppData,
                         size_t *pDataLen, size_t *pConsumed)
{
  cborHead_t  head;

  if(!ppData || !pDataLen)
    return FALSE;
  if(!CborHead(pCbor, len, &head) || head.major != major)
    return FALSE;
  if(head.arg > (uint64_t)(len - head.hdrLen))
    return FALSE;
  if(major == FLYCBOR_TEXT && !CborIsUtf8(&pCbor[head.hdrLen], (size_t)head.arg))
    return FALSE;

  *ppData   = &pCbor[head.hdrLen];
  *pDataLen = (size_t)head.arg;
  if(pConsumed)
    *pConsumed = head.hdrLen + (size_t)head.arg;
  return TRUE;
}

/*!------------------------------------------------------------------------------------------------
  Is this well-formed CBOR? TRUE if one complete, well-formed CBOR item starts at pCbor and fits
  in len bytes. Trailing bytes after the item are allowed (e.g. a CBOR sequence or stream).

  Unlike FlyJsonIsJson(), a single scalar (e.g. 0x01) is valid CBOR.

  Does not check UTF-8 of text strings, see FlyCborGetText().

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @return   TRUE if well-formed CBOR item, FALSE if empty, truncated, invalid or nested too deep
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborIsCbor(const uint8_t *pCbor, size_t len)
{
  return FlyCborSkip(pCbor, len, NULL);
}

/*!------------------------------------------------------------------------------------------------
  Get the major type of the CBOR item at pCbor. Only checks the head (and for bytes/text that the
  string fits in len). Use FlyCborIsCbor() to check a whole item.

  Floats are major type 7, so are returned as FLYCBOR_SIMPLE, but FlyCborGetSimple() fails on
  them. Use FlyCborGetFloat() if FLYCBOR_CFG_FLOAT.

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @return   type (e.g. FLYCBOR_UINT), FLYCBOR_INVALID if empty, truncated or bad additional info
*///-----------------------------------------------------------------------------------------------
flyCborType_t FlyCborGetType(const uint8_t *pCbor, size_t len)
{
  cborHead_t  head;

  if(!CborHead(pCbor, len, &head))
    return FLYCBOR_INVALID;
  if((head.major == FLYCBOR_BYTES || head.major == FLYCBOR_TEXT) && head.arg > (uint64_t)(len - head.hdrLen))
    return FLYCBOR_INVALID;
  return (flyCborType_t)head.major;
}

/*!------------------------------------------------------------------------------------------------
  Get an unsigned integer (major type 0). Accepts non-shortest encodings.

  On failure, *pValue and *pConsumed are not modified.

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @param    pValue    ptr to receive value (required)
  @param    pConsumed ptr to receive # of bytes in this item, may be NULL
  @return   TRUE if worked, FALSE if not major type 0 or truncated
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborGetUint(const uint8_t *pCbor, size_t len, uint64_t *pValue, size_t *pConsumed)
{
  cborHead_t  head;

  if(!pValue || !CborHead(pCbor, len, &head) || head.major != FLYCBOR_UINT)
    return FALSE;
  *pValue = head.arg;
  if(pConsumed)
    *pConsumed = head.hdrLen;
  return TRUE;
}

/*!------------------------------------------------------------------------------------------------
  Get a negative integer (major type 1). The value is -1 - n, where n is the encoded argument.

  Fails if the value doesn't fit in an int64_t (that is, is less than INT64_MIN). On failure,
  *pValue and *pConsumed are not modified.

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @param    pValue    ptr to receive value (required), always negative
  @param    pConsumed ptr to receive # of bytes in this item, may be NULL
  @return   TRUE if worked, FALSE if not major type 1, truncated or out of range
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborGetNint(const uint8_t *pCbor, size_t len, int64_t *pValue, size_t *pConsumed)
{
  cborHead_t  head;

  if(!pValue || !CborHead(pCbor, len, &head) || head.major != FLYCBOR_NINT)
    return FALSE;
  if(head.arg > (uint64_t)INT64_MAX)
    return FALSE;
  *pValue = -1 - (int64_t)head.arg;
  if(pConsumed)
    *pConsumed = head.hdrLen;
  return TRUE;
}

/*!------------------------------------------------------------------------------------------------
  Get a byte string (major type 2). Returns a pointer INTO pCbor, nothing is copied. The data is
  raw binary and NOT '\0' terminated.

  On failure, the outputs are not modified.

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @param    ppData    ptr to receive ptr to the bytes (required)
  @param    pDataLen  ptr to receive length of the bytes (required)
  @param    pConsumed ptr to receive # of bytes in this item (head + data), may be NULL
  @return   TRUE if worked, FALSE if not major type 2 or truncated
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborGetBytes(const uint8_t *pCbor, size_t len, const uint8_t **ppData, size_t *pDataLen,
                       size_t *pConsumed)
{
  return CborGetStr(pCbor, len, FLYCBOR_BYTES, ppData, pDataLen, pConsumed);
}

/*!------------------------------------------------------------------------------------------------
  Get a UTF-8 text string (major type 3). Returns a pointer INTO pCbor, nothing is copied. The
  text is NOT '\0' terminated. Fails if the text is not valid UTF-8.

  On failure, the outputs are not modified.

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @param    ppData    ptr to receive ptr to the text (required)
  @param    pDataLen  ptr to receive length of text in bytes (required)
  @param    pConsumed ptr to receive # of bytes in this item (head + text), may be NULL
  @return   TRUE if worked, FALSE if not major type 3, truncated or invalid UTF-8
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborGetText(const uint8_t *pCbor, size_t len, const uint8_t **ppData, size_t *pDataLen,
                      size_t *pConsumed)
{
  return CborGetStr(pCbor, len, FLYCBOR_TEXT, ppData, pDataLen, pConsumed);
}

/*!------------------------------------------------------------------------------------------------
  Get the count of an array (major type 4) or map (major type 5). For a map, this is the number
  of key/value pairs (per RFC 8949), so a map has 2 * count items following.

  pConsumed is the size of the array/map head only, so pCbor + *pConsumed is the 1st item in the
  array or map. Use FlyCborSkip() to skip the whole array or map.

  On failure, the outputs are not modified.

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @param    pCount    ptr to receive count (array: items, map: pairs) (required)
  @param    pConsumed ptr to receive # of bytes in the head, may be NULL
  @return   TRUE if worked, FALSE if not an array or map, truncated, or indefinite length
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborGetCount(const uint8_t *pCbor, size_t len, size_t *pCount, size_t *pConsumed)
{
  cborHead_t  head;

  if(!pCount || !CborHead(pCbor, len, &head))
    return FALSE;
  if(head.major != FLYCBOR_ARRAY && head.major != FLYCBOR_MAP)
    return FALSE;
  if(head.arg > (uint64_t)SIZE_MAX)
    return FALSE;
  *pCount = (size_t)head.arg;
  if(pConsumed)
    *pConsumed = head.hdrLen;
  return TRUE;
}

/*!------------------------------------------------------------------------------------------------
  Get a tag number (major type 6). The tag is NOT unwrapped: pCbor + *pConsumed is the tagged
  item, which the caller decodes. For example, tag 1 (epoch time) is followed by an integer.

  On failure, the outputs are not modified.

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @param    pTag      ptr to receive the tag number (required)
  @param    pConsumed ptr to receive # of bytes in the tag head only, may be NULL
  @return   TRUE if worked, FALSE if not major type 6 or truncated
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborGetTag(const uint8_t *pCbor, size_t len, uint64_t *pTag, size_t *pConsumed)
{
  cborHead_t  head;

  if(!pTag || !CborHead(pCbor, len, &head) || head.major != FLYCBOR_TAG)
    return FALSE;
  *pTag = head.arg;
  if(pConsumed)
    *pConsumed = head.hdrLen;
  return TRUE;
}

/*!------------------------------------------------------------------------------------------------
  Get a simple value (major type 7): 0-19, 20 (false), 21 (true), 22 (null), 23 (undefined) or
  32-255. Fails on floats, which are also major type 7.

  On failure, the outputs are not modified.

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @param    pSimple   ptr to receive the simple value (required)
  @param    pConsumed ptr to receive # of bytes in this item (1 or 2), may be NULL
  @return   TRUE if worked, FALSE if not a simple value
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborGetSimple(const uint8_t *pCbor, size_t len, uint8_t *pSimple, size_t *pConsumed)
{
  cborHead_t  head;

  if(!pSimple || !CborHead(pCbor, len, &head) || head.major != FLYCBOR_SIMPLE)
    return FALSE;
  if(head.ai > CBOR_AI_U8)
    return FALSE;   // float
  *pSimple = (uint8_t)head.arg;
  if(pConsumed)
    *pConsumed = head.hdrLen;
  return TRUE;
}

/*!------------------------------------------------------------------------------------------------
  Get a boolean (simple value 20 false or 21 true).

  On failure, the outputs are not modified.

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @param    pValue    ptr to receive TRUE or FALSE (required)
  @param    pConsumed ptr to receive # of bytes in this item (always 1), may be NULL
  @return   TRUE if a bool, FALSE if not
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborGetBool(const uint8_t *pCbor, size_t len, bool_t *pValue, size_t *pConsumed)
{
  uint8_t   simple;
  size_t    consumed;

  if(!pValue || !FlyCborGetSimple(pCbor, len, &simple, &consumed))
    return FALSE;
  if(simple != FLYCBOR_SIMPLE_FALSE && simple != FLYCBOR_SIMPLE_TRUE)
    return FALSE;
  *pValue = (simple == FLYCBOR_SIMPLE_TRUE) ? TRUE : FALSE;
  if(pConsumed)
    *pConsumed = consumed;
  return TRUE;
}

/*!------------------------------------------------------------------------------------------------
  Is this CBOR null (simple value 22)? null is always exactly 1 byte (0xf6).

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @return   TRUE if null, FALSE if not
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborIsNull(const uint8_t *pCbor, size_t len)
{
  uint8_t   simple;

  return (FlyCborGetSimple(pCbor, len, &simple, NULL) && simple == FLYCBOR_SIMPLE_NULL) ? TRUE : FALSE;
}

#if FLYCBOR_CFG_FLOAT
/*-------------------------------------------------------------------------------------------------
  Convert IEEE 754 half (16-bit) to double without libm. Handles zero, subnormal, inf and NaN.
-------------------------------------------------------------------------------------------------*/
static double CborHalfToDouble(uint16_t half)
{
  uint64_t  sign = (uint64_t)(half >> 15) << 63;
  int       exp  = (half >> 10) & 0x1f;
  uint64_t  mant = half & 0x3ff;
  uint64_t  bits;
  double    value;

  if(exp == 0x1f)                       // inf or NaN
    bits = sign | (0x7ffULL << 52) | (mant << 42);
  else if(exp == 0)
  {
    if(mant == 0)                       // +/- 0
      bits = sign;
    else                                // subnormal: normalize
    {
      exp = 1;
      while((mant & 0x400) == 0)
      {
        mant <<= 1;
        --exp;
      }
      mant &= 0x3ff;
      bits = sign | ((uint64_t)(exp - 15 + 1023) << 52) | (mant << 42);
    }
  }
  else
    bits = sign | ((uint64_t)(exp - 15 + 1023) << 52) | (mant << 42);

  memcpy(&value, &bits, sizeof(value));
  return value;
}

/*!------------------------------------------------------------------------------------------------
  Get a floating point value: half (16-bit), single (32-bit) or double (64-bit) precision.
  Assumes IEEE 754 float and double on the target. Does not need libm.

  On failure, the outputs are not modified.

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @param    pValue    ptr to receive the value as a double (required)
  @param    pConsumed ptr to receive # of bytes in this item (3, 5 or 9), may be NULL
  @return   TRUE if worked, FALSE if not a float
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborGetFloat(const uint8_t *pCbor, size_t len, double *pValue, size_t *pConsumed)
{
  cborHead_t  head;
  uint32_t    bits32;
  float       f32;
  double      value;

  if(!pValue || !CborHead(pCbor, len, &head) || head.major != FLYCBOR_SIMPLE)
    return FALSE;

  if(head.ai == CBOR_AI_U16)
    value = CborHalfToDouble((uint16_t)head.arg);
  else if(head.ai == CBOR_AI_U32)
  {
    bits32 = (uint32_t)head.arg;
    memcpy(&f32, &bits32, sizeof(f32));
    value = (double)f32;
  }
  else if(head.ai == CBOR_AI_U64)
    memcpy(&value, &head.arg, sizeof(value));
  else
    return FALSE;

  *pValue = value;
  if(pConsumed)
    *pConsumed = head.hdrLen;
  return TRUE;
}
#endif // FLYCBOR_CFG_FLOAT

/*!------------------------------------------------------------------------------------------------
  Skip one complete CBOR item, including all nested arrays, maps and tagged items.

  Not recursive. Uses a fixed stack of FLYCBOR_MAX_LEVEL entries, so fails if non-empty arrays or
  maps are nested deeper than FLYCBOR_MAX_LEVEL. Skips floats even if FLYCBOR_CFG_FLOAT is 0.
  Does not check UTF-8 in text strings.

  @param    pCbor     ptr to CBOR data
  @param    len       length of CBOR data in bytes
  @param    pConsumed ptr to receive # of bytes in the whole item, may be NULL
  @return   TRUE if a well-formed item was skipped, FALSE if empty, truncated, invalid or too deep
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborSkip(const uint8_t *pCbor, size_t len, size_t *pConsumed)
{
  uint64_t    aRemaining[FLYCBOR_MAX_LEVEL];
  unsigned    depth = 0;
  size_t      pos   = 0;
  cborHead_t  head;
  uint64_t    n;

  if(pCbor == NULL)
    return FALSE;

  while(TRUE)
  {
    if(!CborHead(&pCbor[pos], len - pos, &head))
      return FALSE;
    pos += head.hdrLen;

    if(head.major == FLYCBOR_BYTES || head.major == FLYCBOR_TEXT)
    {
      if(head.arg > (uint64_t)(len - pos))
        return FALSE;
      pos += (size_t)head.arg;
    }
    else if(head.major == FLYCBOR_TAG)
    {
      continue;   // tagged item follows, it completes this slot
    }
    else if(head.major == FLYCBOR_ARRAY || head.major == FLYCBOR_MAP)
    {
      n = head.arg;
      if(head.major == FLYCBOR_MAP)
      {
        if(n > UINT64_MAX / 2)
          return FALSE;
        n *= 2;
      }

      // each item is at least 1 byte, so can quickly reject impossible counts
      if(n > (uint64_t)(len - pos))
        return FALSE;
      if(n)
      {
        if(depth >= FLYCBOR_MAX_LEVEL)
          return FALSE;
        aRemaining[depth++] = n;
        continue;
      }
    }

    // an item completed, which may complete its parent(s)
    while(depth && --aRemaining[depth - 1] == 0)
      --depth;
    if(depth == 0)
      break;
  }

  if(pConsumed)
    *pConsumed = pos;
  return TRUE;
}

/*!------------------------------------------------------------------------------------------------
  Initialize a CBOR encoder in caller supplied memory (e.g. on the stack). No heap is used.

  Do NOT call FlyCborFree() on it (it is safe, but does nothing except invalidate the handle).
  Use the address as the handle, e.g. FlyCborPutUint(&cbor, 5).

  @param    pCbor     ptr to encoder state
  @param    pDst      ptr to output buffer, or NULL to only compute size
  @param    maxSize   size of pDst in bytes (ignored if pDst is NULL)
  @return   TRUE if worked, FALSE if pCbor is NULL
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborInit(flyCbor_t *pCbor, uint8_t *pDst, size_t maxSize)
{
  if(!pCbor)
    return FALSE;

  memset(pCbor, 0, sizeof(*pCbor));
  pCbor->sanchk   = FLYCBOR_SANCHK;
  pCbor->pDst     = pDst;
  pCbor->maxSize  = pDst ? maxSize : SIZE_MAX;
  return TRUE;
}

/*!------------------------------------------------------------------------------------------------
  Create a new CBOR encoder on the heap (FlyAlloc()). Free it with FlyCborFree(). See also
  FlyCborInit() which needs no heap.

  If pDst is NULL, nothing is written, but FlyCborLen() is the exact buffer size needed.

  @param    pDst      ptr to output buffer, or NULL to only compute size
  @param    maxSize   size of pDst in bytes (ignored if pDst is NULL)
  @return   NULL if failed, handle to encoder otherwise
*///-----------------------------------------------------------------------------------------------
hFlyCbor_t FlyCborNew(uint8_t *pDst, size_t maxSize)
{
  flyCbor_t   *pCbor;

  pCbor = FlyAlloc(sizeof(*pCbor));
  if(pCbor)
  {
    FlyCborInit(pCbor, pDst, maxSize);
    pCbor->fAlloc = TRUE;
  }
  return pCbor;
}

/*!------------------------------------------------------------------------------------------------
  Is this a valid CBOR encoder handle?

  @param    hCbor     handle from FlyCborNew() or ptr to flyCbor_t from FlyCborInit()
  @return   TRUE if valid handle, FALSE if not
*///-----------------------------------------------------------------------------------------------
bool_t FlyCborIsHandle(hFlyCbor_t hCbor)
{
  flyCbor_t   *pCbor = hCbor;

  return (pCbor && pCbor->sanchk == FLYCBOR_SANCHK) ? TRUE : FALSE;
}

/*!------------------------------------------------------------------------------------------------
  Free the CBOR encoder. Does not free pDst. If from FlyCborInit(), only invalidates the handle.

  @param    hCbor     handle from FlyCborNew()
  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyCborFree(hFlyCbor_t hCbor)
{
  flyCbor_t   *pCbor = hCbor;

  FlyAssertDbg(FlyCborIsHandle(hCbor));
  if(FlyCborIsHandle(hCbor))
  {
    pCbor->sanchk = 0;
    if(pCbor->fAlloc)
      FlyFree(pCbor);
  }
}

/*!------------------------------------------------------------------------------------------------
  Get the encoded length so far. Returns 0 if an error occurred (e.g. pDst overflow or a map with
  an odd number of items), so the output must not be used.

  With pDst NULL (size-only), this is the exact buffer size needed to encode the same items.

  @param    hCbor     handle to encoder
  @return   # of bytes encoded, or 0 if error
*///-----------------------------------------------------------------------------------------------
size_t FlyCborLen(hFlyCbor_t hCbor)
{
  flyCbor_t   *pCbor = hCbor;

  if(!FlyCborIsHandle(hCbor) || pCbor->fError)
    return 0;
  return pCbor->len;
}

/*-------------------------------------------------------------------------------------------------
  Append a head and optional data. Doesn't count it as an item. Returns bytes appended or 0.
  Never writes past maxSize. On overflow sets the error flag.
-------------------------------------------------------------------------------------------------*/
static size_t CborAppend(flyCbor_t *pCbor, unsigned major, uint64_t arg, const uint8_t *pData, size_t dataLen)
{
  uint8_t   aHead[CBOR_HDR_MAX];
  size_t    hdrLen;

  if(!FlyCborIsHandle(pCbor) || pCbor->fError)
    return 0;

  hdrLen = CborHeadMake(aHead, major, arg);
  if(dataLen > SIZE_MAX - hdrLen || hdrLen + dataLen > pCbor->maxSize - pCbor->len)
  {
    pCbor->fError = TRUE;
    return 0;
  }

  if(pCbor->pDst)
  {
    memcpy(&pCbor->pDst[pCbor->len], aHead, hdrLen);
    if(dataLen)
      memcpy(&pCbor->pDst[pCbor->len + hdrLen], pData, dataLen);
  }
  pCbor->len += hdrLen + dataLen;

  return hdrLen + dataLen;
}

/*-------------------------------------------------------------------------------------------------
  Append an item (counts as 1 item in the current array or map)
-------------------------------------------------------------------------------------------------*/
static size_t CborPutItem(flyCbor_t *pCbor, unsigned major, uint64_t arg, const uint8_t *pData, size_t dataLen)
{
  size_t len = CborAppend(pCbor, major, arg, pData, dataLen);
  if(len)
    ++pCbor->aLevel[pCbor->level].count;
  return len;
}

/*!------------------------------------------------------------------------------------------------
  Put an unsigned integer (major type 0) using the shortest encoding.

  All FlyCborPut...() functions return 0 and write nothing if the item doesn't fit. After that,
  the encoder is in error: all further Puts return 0 and FlyCborLen() returns 0.

  @param    hCbor     handle to encoder
  @param    value     0 - UINT64_MAX
  @return   # of bytes added (1-9), or 0 if failed
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutUint(hFlyCbor_t hCbor, uint64_t value)
{
  return CborPutItem(hCbor, FLYCBOR_UINT, value, NULL, 0);
}

/*!------------------------------------------------------------------------------------------------
  Put a negative integer (major type 1) using the shortest encoding. Value must be negative; use
  FlyCborPutUint() for 0 and positive values.

  @param    hCbor     handle to encoder
  @param    value     -1 to INT64_MIN
  @return   # of bytes added (1-9), or 0 if failed (including value >= 0)
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutNint(hFlyCbor_t hCbor, int64_t value)
{
  if(value >= 0)
    return 0;
  return CborPutItem(hCbor, FLYCBOR_NINT, (uint64_t)(-(value + 1)), NULL, 0);
}

/*!------------------------------------------------------------------------------------------------
  Put a byte string (major type 2). Raw binary, any content.

  @param    hCbor     handle to encoder
  @param    pData     ptr to data (may be NULL only if len is 0)
  @param    len       length of data in bytes
  @return   # of bytes added, or 0 if failed
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutBytes(hFlyCbor_t hCbor, const uint8_t *pData, size_t len)
{
  if(!pData && len)
    return 0;
  return CborPutItem(hCbor, FLYCBOR_BYTES, len, pData, len);
}

/*!------------------------------------------------------------------------------------------------
  Put a UTF-8 text string (major type 3). Length is given, so the text need not be '\0'
  terminated. Invalid UTF-8 is rejected (returns 0, but does NOT put the encoder in error).

  @param    hCbor     handle to encoder
  @param    pData     ptr to UTF-8 text (may be NULL only if len is 0)
  @param    len       length of text in bytes
  @return   # of bytes added, or 0 if failed
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutText(hFlyCbor_t hCbor, const uint8_t *pData, size_t len)
{
  if((!pData && len) || (len && !CborIsUtf8(pData, len)))
    return 0;
  return CborPutItem(hCbor, FLYCBOR_TEXT, len, pData, len);
}

/*!------------------------------------------------------------------------------------------------
  Put a map key from a C string, e.g. "name". Same as FlyCborPutText(hCbor, szKey, strlen(szKey)).

  In a map, the key counts as one item. The next Put is the value.

  @param    hCbor     handle to encoder
  @param    szKey     '\0' terminated UTF-8 string
  @return   # of bytes added, or 0 if failed
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutKey(hFlyCbor_t hCbor, const char *szKey)
{
  if(!szKey)
    return 0;
  return FlyCborPutText(hCbor, (const uint8_t *)szKey, strlen(szKey));
}

/*!------------------------------------------------------------------------------------------------
  Put a boolean (0xf5 true or 0xf4 false)

  @param    hCbor     handle to encoder
  @param    value     TRUE or FALSE
  @return   1, or 0 if failed
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutBool(hFlyCbor_t hCbor, bool_t value)
{
  return CborPutItem(hCbor, FLYCBOR_SIMPLE, value ? FLYCBOR_SIMPLE_TRUE : FLYCBOR_SIMPLE_FALSE, NULL, 0);
}

/*!------------------------------------------------------------------------------------------------
  Put null (0xf6)

  @param    hCbor     handle to encoder
  @return   1, or 0 if failed
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutNull(hFlyCbor_t hCbor)
{
  return CborPutItem(hCbor, FLYCBOR_SIMPLE, FLYCBOR_SIMPLE_NULL, NULL, 0);
}

/*!------------------------------------------------------------------------------------------------
  Put a simple value (major type 7): 0-23 (1 byte) or 32-255 (0xf8 + 1 byte). Simple values
  24-31 are not well-formed (RFC 8949 3.3) and are rejected (returns 0, encoder not in error).
  false, true and null can also be put with FlyCborPutBool() and FlyCborPutNull().

  @param    hCbor     handle to encoder
  @param    simple    0-23 or 32-255 (e.g. FLYCBOR_SIMPLE_UNDEFINED)
  @return   1 or 2, or 0 if failed
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutSimple(hFlyCbor_t hCbor, uint8_t simple)
{
  if(simple >= 24 && simple < 32)
    return 0;
  return CborPutItem(hCbor, FLYCBOR_SIMPLE, simple, NULL, 0);
}

/*!------------------------------------------------------------------------------------------------
  Put a tag (major type 6). The next Put is the tagged item. The tag and its item together count
  as one item in the current array or map.

  @param    hCbor     handle to encoder
  @param    tag       tag number, e.g. 1 for epoch-based date/time
  @return   # of bytes added (1-9), or 0 if failed
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutTag(hFlyCbor_t hCbor, uint64_t tag)
{
  return CborAppend(hCbor, FLYCBOR_TAG, tag, NULL, 0);
}

#if FLYCBOR_CFG_FLOAT
/*!------------------------------------------------------------------------------------------------
  Put a floating point value, always as a 64-bit double (0xfb + 8 bytes).

  @param    hCbor     handle to encoder
  @param    value     the double
  @return   9, or 0 if failed
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutFloat(hFlyCbor_t hCbor, double value)
{
  flyCbor_t  *pCbor = hCbor;
  uint8_t     aBuf[CBOR_HDR_MAX];
  uint64_t    bits;
  size_t      len;
  unsigned    i;

  // CborHeadMake() would pick shortest, so build the 9 byte item by hand
  memcpy(&bits, &value, sizeof(bits));
  aBuf[0] = (FLYCBOR_SIMPLE << 5) | CBOR_AI_U64;
  for(i = 8; i >= 1; --i)
  {
    aBuf[i] = (uint8_t)(bits & 0xff);
    bits >>= 8;
  }

  if(!FlyCborIsHandle(hCbor) || pCbor->fError)
    return 0;
  if(sizeof(aBuf) > pCbor->maxSize - pCbor->len)
  {
    pCbor->fError = TRUE;
    return 0;
  }
  if(pCbor->pDst)
    memcpy(&pCbor->pDst[pCbor->len], aBuf, sizeof(aBuf));
  pCbor->len += sizeof(aBuf);
  len = sizeof(aBuf);
  ++pCbor->aLevel[pCbor->level].count;

  return len;
}
#endif // FLYCBOR_CFG_FLOAT

/*!------------------------------------------------------------------------------------------------
  Begin an array or map. Use FlyCborPutEnd() to end it. No count needed up front.

  Writes a 1-byte header (0x80 or 0xa0) that FlyCborPutEnd() fills in. Counts as one item in the
  parent array or map. Asserts if type is not FLYCBOR_ARRAY or FLYCBOR_MAP, or if nested deeper
  than FLYCBOR_MAX_LEVEL - 1.

  @param    hCbor     handle to encoder
  @param    type      FLYCBOR_ARRAY or FLYCBOR_MAP
  @return   1, or 0 if failed
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutBegin(hFlyCbor_t hCbor, flyCborType_t type)
{
  flyCbor_t  *pCbor = hCbor;
  size_t      hdrOff;
  size_t      len = 0;

  if(FlyCborIsHandle(hCbor) && !pCbor->fError)
  {
    if(type != FLYCBOR_ARRAY && type != FLYCBOR_MAP)
    {
      FlyAssertFail("type must be FLYCBOR_ARRAY or FLYCBOR_MAP");
      return 0;
    }
    FlyAssert(pCbor->level + 1 < FLYCBOR_MAX_LEVEL);
    if(pCbor->level + 1 >= FLYCBOR_MAX_LEVEL)
    {
      pCbor->fError = TRUE;
      return 0;
    }

    hdrOff = pCbor->len;
    len = CborPutItem(pCbor, type, 0, NULL, 0);
    if(len)
    {
      ++pCbor->level;
      pCbor->aLevel[pCbor->level].hdrOff = hdrOff;
      pCbor->aLevel[pCbor->level].count  = 0;
      pCbor->aLevel[pCbor->level].type   = type;
    }
  }

  return len;
}

/*!------------------------------------------------------------------------------------------------
  End an array or map started by FlyCborPutBegin(). Fills in the count, using the shortest
  header. If there are more than 23 items (map: pairs), the header grows by 1, 2, 4 or 8 bytes
  and the contents are moved up (memmove).

  Asserts if type doesn't match FlyCborPutBegin(). A map with an odd number of items (a key with
  no value) returns 0 and puts the encoder in error (FlyCborLen() returns 0).

  @param    hCbor     handle to encoder
  @param    type      FLYCBOR_ARRAY or FLYCBOR_MAP, same as FlyCborPutBegin()
  @return   # of bytes the header grew (0, 1, 2, 4 or 8), 0 if failed
*///-----------------------------------------------------------------------------------------------
size_t FlyCborPutEnd(hFlyCbor_t hCbor, flyCborType_t type)
{
  flyCbor_t        *pCbor = hCbor;
  flyCborLevel_t   *pLevel;
  uint8_t           aHead[CBOR_HDR_MAX];
  size_t            hdrLen;
  size_t            grow = 0;
  uint64_t          n;

  if(FlyCborIsHandle(hCbor) && !pCbor->fError)
  {
    pLevel = &pCbor->aLevel[pCbor->level];
    FlyAssert(pCbor->level > 0 && pLevel->type == type);
    if(pCbor->level == 0 || pLevel->type != type)
    {
      pCbor->fError = TRUE;
      return 0;
    }

    n = pLevel->count;
    if(type == FLYCBOR_MAP)
    {
      if(n & 1)
      {
        pCbor->fError = TRUE;
        return 0;
      }
      n /= 2;
    }

    hdrLen = CborHeadMake(aHead, type, n);
    grow   = hdrLen - 1;
    if(grow > pCbor->maxSize - pCbor->len)
    {
      pCbor->fError = TRUE;
      return 0;
    }

    if(pCbor->pDst)
    {
      if(grow)
        memmove(&pCbor->pDst[pLevel->hdrOff + hdrLen], &pCbor->pDst[pLevel->hdrOff + 1],
                pCbor->len - (pLevel->hdrOff + 1));
      memcpy(&pCbor->pDst[pLevel->hdrOff], aHead, hdrLen);
    }
    pCbor->len += grow;
    --pCbor->level;
  }

  return grow;
}
