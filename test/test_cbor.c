/*!************************************************************************************************
  @ingroup flytest
  @file test_cbor.c

  Test cases for CBOR subsystem, including JSON to CBOR and back again with FlyJson

  Usage: test_cbor [test options] [file.json...]

  Copyright 2024 Drew Gislason
  license: MIT <https://mit-license.org>
*///***********************************************************************************************
#include "Fly.h"
#include "FlyTest.h"
#include "FlyCbor.h"
#include "FlyJson.h"
#include "FlyFile.h"
#include "FlyMem.h"

#define TC_MAX_JSON_FILES   8
static const char  *m_aszJsonFiles[TC_MAX_JSON_FILES];
static unsigned     m_numJsonFiles;

// a JSON file that covers the FlyJson data model. No floats, no escapes. Includes array-in-array.
static const char m_szJsonFixture[] = {
  "{\"bool\":true,"
  "\"number\":5,"
  "\"string\":\"string\","
  "\"boolArray\":[true,false,true],"
  "\"numberArray\":[-1,2,3,0,23,24,-24,-25,255,256,65535,65536,2147483647,-2147483648,"
    "9007199254740993,-9007199254740993,9223372036854775807],"
  "\"stringArray\":[\"the quick brown fox jumped over the lazy dog's back\",\"every good boy does fine\",\"\"],"
  "\"emptyArray\":[],"
  "\"emptyObj\":{},"
  "\"null\":null,"
  "\"mixedArray\":[null,1,\"two\",false,{},{\"x\":-1},[]],"
  "\"matrix\":[[1,2],[3],[],[true,{\"y\":[null]}]],"
  "\"utf8\":\"\xe6\xb7\xb1\xe3\x81\x84 caf\xc3\xa9 \xf0\x9f\x98\x80\","
  "\"\xe6\xb7\xb1\xe3\x81\x84\":\"utf-8 key\","
  "\"obj\":{\"one\":1,\"two\":true,\"three\":\"three\",\"nested\":{\"deep\":[{\"deeper\":{\"deepest\":-42}}]}},"
  "\"objArray\":[{\"a\":1,\"b\":true,\"c\":\"three\"},{\"a\":4,\"b\":false,\"c\":\"six\"}]"
  "}"
};

/*-------------------------------------------------------------------------------------------------
  Helper: compare encoded bytes to expected, dump both if different
-------------------------------------------------------------------------------------------------*/
static bool_t TcCborCmp(const uint8_t *pGot, size_t gotLen, const uint8_t *pExp, size_t expLen)
{
  if(gotLen != expLen || memcmp(pGot, pExp, expLen) != 0)
  {
    FlyTestPrintf("\n  got %zu bytes:\n", gotLen);
    FlyTestDump(pGot, (unsigned)gotLen);
    FlyTestPrintf("  expected %zu bytes:\n", expLen);
    FlyTestDump(pExp, (unsigned)expLen);
    return FALSE;
  }
  return TRUE;
}

typedef enum { TC_UINT, TC_NINT, TC_BOOL, TC_NULL, TC_TEXT, TC_BYTES } tcKind_t;

typedef struct
{
  tcKind_t        kind;
  uint64_t        u;
  int64_t         i;
  const char     *sz;       // text or bytes
  size_t          szLen;
  const uint8_t  *pExp;
  size_t          expLen;
} tcVector_t;

#define V(...)  (const uint8_t []){ __VA_ARGS__ }, sizeof((const uint8_t []){ __VA_ARGS__ })

/*!------------------------------------------------------------------------------------------------
  RFC 8949 Appendix A vectors (no floats), encode and decode
*///-----------------------------------------------------------------------------------------------
void TcCborRfcScalars(void)
{
  const tcVector_t aVec[] =
  {
    { TC_UINT, 0ULL,                  0, NULL, 0, V(0x00) },
    { TC_UINT, 1ULL,                  0, NULL, 0, V(0x01) },
    { TC_UINT, 10ULL,                 0, NULL, 0, V(0x0a) },
    { TC_UINT, 23ULL,                 0, NULL, 0, V(0x17) },
    { TC_UINT, 24ULL,                 0, NULL, 0, V(0x18, 0x18) },
    { TC_UINT, 25ULL,                 0, NULL, 0, V(0x18, 0x19) },
    { TC_UINT, 100ULL,                0, NULL, 0, V(0x18, 0x64) },
    { TC_UINT, 1000ULL,               0, NULL, 0, V(0x19, 0x03, 0xe8) },
    { TC_UINT, 1000000ULL,            0, NULL, 0, V(0x1a, 0x00, 0x0f, 0x42, 0x40) },
    { TC_UINT, 1000000000000ULL,      0, NULL, 0, V(0x1b, 0x00, 0x00, 0x00, 0xe8, 0xd4, 0xa5, 0x10, 0x00) },
    { TC_UINT, 18446744073709551615ULL, 0, NULL, 0, V(0x1b, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff) },
    { TC_NINT, 0, -1,                    NULL, 0, V(0x20) },
    { TC_NINT, 0, -10,                   NULL, 0, V(0x29) },
    { TC_NINT, 0, -24,                   NULL, 0, V(0x37) },
    { TC_NINT, 0, -25,                   NULL, 0, V(0x38, 0x18) },
    { TC_NINT, 0, -100,                  NULL, 0, V(0x38, 0x63) },
    { TC_NINT, 0, -1000,                 NULL, 0, V(0x39, 0x03, 0xe7) },
    { TC_NINT, 0, INT64_MIN,             NULL, 0, V(0x3b, 0x7f, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff) },
    { TC_BOOL, 0, 0,                     NULL, 0, V(0xf4) },
    { TC_BOOL, 1, 0,                     NULL, 0, V(0xf5) },
    { TC_NULL, 0, 0,                     NULL, 0, V(0xf6) },
    { TC_BYTES, 0, 0, "",                0, V(0x40) },
    { TC_BYTES, 0, 0, "\x01\x02\x03\x04", 4, V(0x44, 0x01, 0x02, 0x03, 0x04) },
    { TC_TEXT, 0, 0, "",                 0, V(0x60) },
    { TC_TEXT, 0, 0, "a",                1, V(0x61, 0x61) },
    { TC_TEXT, 0, 0, "IETF",             4, V(0x64, 0x49, 0x45, 0x54, 0x46) },
    { TC_TEXT, 0, 0, "\"\\",             2, V(0x62, 0x22, 0x5c) },
    { TC_TEXT, 0, 0, "\xc3\xbc",         2, V(0x62, 0xc3, 0xbc) },
    { TC_TEXT, 0, 0, "\xe6\xb0\xb4",     3, V(0x63, 0xe6, 0xb0, 0xb4) },
    { TC_TEXT, 0, 0, "\xf0\x90\x85\x91", 4, V(0x64, 0xf0, 0x90, 0x85, 0x91) },
  };
  uint8_t         aBuf[16];
  flyCbor_t       cbor;
  unsigned        i;
  size_t          len;
  size_t          consumed;
  uint64_t        u;
  int64_t         n;
  bool_t          f;
  const uint8_t  *pData;
  size_t          dataLen;

  FlyTestBegin();

  for(i = 0; i < NumElements(aVec); ++i)
  {
    // encode
    FlyTestAssert(FlyCborInit(&cbor, aBuf, sizeof(aBuf)));
    switch(aVec[i].kind)
    {
      case TC_UINT:  len = FlyCborPutUint(&cbor, aVec[i].u); break;
      case TC_NINT:  len = FlyCborPutNint(&cbor, aVec[i].i); break;
      case TC_BOOL:  len = FlyCborPutBool(&cbor, aVec[i].u ? TRUE : FALSE); break;
      case TC_NULL:  len = FlyCborPutNull(&cbor); break;
      case TC_TEXT:  len = FlyCborPutText(&cbor, (const uint8_t *)aVec[i].sz, aVec[i].szLen); break;
      default:       len = FlyCborPutBytes(&cbor, (const uint8_t *)aVec[i].sz, aVec[i].szLen); break;
    }
    if(len != aVec[i].expLen || FlyCborLen(&cbor) != len)
    {
      FlyTestPrintf("vector %u: len %zu\n", i, len);
      FlyTestFailed();
    }
    if(!TcCborCmp(aBuf, len, aVec[i].pExp, aVec[i].expLen))
      FlyTestFailed();

    // decode
    FlyTestAssert(FlyCborIsCbor(aVec[i].pExp, aVec[i].expLen));
    consumed = 0;
    switch(aVec[i].kind)
    {
      case TC_UINT:
        FlyTestAssert(FlyCborGetType(aVec[i].pExp, aVec[i].expLen) == FLYCBOR_UINT);
        FlyTestAssert(FlyCborGetUint(aVec[i].pExp, aVec[i].expLen, &u, &consumed) && u == aVec[i].u);
      break;
      case TC_NINT:
        FlyTestAssert(FlyCborGetType(aVec[i].pExp, aVec[i].expLen) == FLYCBOR_NINT);
        FlyTestAssert(FlyCborGetNint(aVec[i].pExp, aVec[i].expLen, &n, &consumed) && n == aVec[i].i);
      break;
      case TC_BOOL:
        FlyTestAssert(FlyCborGetType(aVec[i].pExp, aVec[i].expLen) == FLYCBOR_SIMPLE);
        FlyTestAssert(FlyCborGetBool(aVec[i].pExp, aVec[i].expLen, &f, &consumed) && f == (aVec[i].u ? TRUE : FALSE));
        FlyTestAssert(!FlyCborIsNull(aVec[i].pExp, aVec[i].expLen));
      break;
      case TC_NULL:
        FlyTestAssert(FlyCborIsNull(aVec[i].pExp, aVec[i].expLen));
        FlyTestAssert(!FlyCborGetBool(aVec[i].pExp, aVec[i].expLen, &f, &consumed));
        consumed = 1;
      break;
      case TC_TEXT:
        FlyTestAssert(FlyCborGetType(aVec[i].pExp, aVec[i].expLen) == FLYCBOR_TEXT);
        FlyTestAssert(FlyCborGetText(aVec[i].pExp, aVec[i].expLen, &pData, &dataLen, &consumed));
        FlyTestAssert(dataLen == aVec[i].szLen && memcmp(pData, aVec[i].sz, dataLen) == 0);
        FlyTestAssert(!FlyCborGetBytes(aVec[i].pExp, aVec[i].expLen, &pData, &dataLen, NULL));
      break;
      default:
        FlyTestAssert(FlyCborGetType(aVec[i].pExp, aVec[i].expLen) == FLYCBOR_BYTES);
        FlyTestAssert(FlyCborGetBytes(aVec[i].pExp, aVec[i].expLen, &pData, &dataLen, &consumed));
        FlyTestAssert(dataLen == aVec[i].szLen && memcmp(pData, aVec[i].sz, dataLen) == 0);
      break;
    }
    FlyTestAssert(consumed == aVec[i].expLen);
  }

  // PutNint() refuses values >= 0
  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyTestAssert(FlyCborPutNint(&cbor, 0) == 0);
  FlyTestAssert(FlyCborPutNint(&cbor, 5) == 0);
  FlyTestAssert(FlyCborLen(&cbor) == 0);

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  RFC 8949 Appendix A arrays and maps, built with PutBegin/PutEnd
*///-----------------------------------------------------------------------------------------------
void TcCborRfcContainers(void)
{
  static const uint8_t aEmptyArray[] = { 0x80 };
  static const uint8_t aArray123[]   = { 0x83, 0x01, 0x02, 0x03 };
  static const uint8_t aNested[]     = { 0x83, 0x01, 0x82, 0x02, 0x03, 0x82, 0x04, 0x05 };  // [1, [2, 3], [4, 5]]
  static const uint8_t aEmptyMap[]   = { 0xa0 };
  static const uint8_t aMapA1[]      = { 0xa1, 0x61, 0x61, 0x01 };
  // {"a": 1, "b": [2, 3]}
  static const uint8_t aMapAB[]      = { 0xa2, 0x61, 0x61, 0x01, 0x61, 0x62, 0x82, 0x02, 0x03 };
  // ["a", {"b": "c"}]
  static const uint8_t aArrMap[]     = { 0x82, 0x61, 0x61, 0xa1, 0x61, 0x62, 0x61, 0x63 };
  uint8_t     aBuf[32];
  flyCbor_t   cbor;
  size_t      sum;
  size_t      count;
  size_t      consumed;

  FlyTestBegin();

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  sum  = FlyCborPutBegin(&cbor, FLYCBOR_ARRAY);
  sum += FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);
  FlyTestAssert(sum == FlyCborLen(&cbor));
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aEmptyArray, sizeof(aEmptyArray)));

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyCborPutBegin(&cbor, FLYCBOR_ARRAY);
  FlyCborPutUint(&cbor, 1);
  FlyCborPutUint(&cbor, 2);
  FlyCborPutUint(&cbor, 3);
  FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aArray123, sizeof(aArray123)));

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyCborPutBegin(&cbor, FLYCBOR_ARRAY);
  FlyCborPutUint(&cbor, 1);
  FlyCborPutBegin(&cbor, FLYCBOR_ARRAY);
  FlyCborPutUint(&cbor, 2);
  FlyCborPutUint(&cbor, 3);
  FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);
  FlyCborPutBegin(&cbor, FLYCBOR_ARRAY);
  FlyCborPutUint(&cbor, 4);
  FlyCborPutUint(&cbor, 5);
  FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);
  FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aNested, sizeof(aNested)));

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyCborPutBegin(&cbor, FLYCBOR_MAP);
  FlyCborPutEnd(&cbor, FLYCBOR_MAP);
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aEmptyMap, sizeof(aEmptyMap)));

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyCborPutBegin(&cbor, FLYCBOR_MAP);
  FlyCborPutKey(&cbor, "a");
  FlyCborPutUint(&cbor, 1);
  FlyCborPutEnd(&cbor, FLYCBOR_MAP);
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aMapA1, sizeof(aMapA1)));

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  sum  = FlyCborPutBegin(&cbor, FLYCBOR_MAP);
  sum += FlyCborPutKey(&cbor, "a");
  sum += FlyCborPutUint(&cbor, 1);
  sum += FlyCborPutKey(&cbor, "b");
  sum += FlyCborPutBegin(&cbor, FLYCBOR_ARRAY);
  sum += FlyCborPutUint(&cbor, 2);
  sum += FlyCborPutUint(&cbor, 3);
  sum += FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);
  sum += FlyCborPutEnd(&cbor, FLYCBOR_MAP);
  FlyTestAssert(sum == FlyCborLen(&cbor));
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aMapAB, sizeof(aMapAB)));

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyCborPutBegin(&cbor, FLYCBOR_ARRAY);
  FlyCborPutKey(&cbor, "a");
  FlyCborPutBegin(&cbor, FLYCBOR_MAP);
  FlyCborPutKey(&cbor, "b");
  FlyCborPutKey(&cbor, "c");
  FlyCborPutEnd(&cbor, FLYCBOR_MAP);
  FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aArrMap, sizeof(aArrMap)));

  // decode the map: count is pairs, consumed is header only
  FlyTestAssert(FlyCborGetType(aMapAB, sizeof(aMapAB)) == FLYCBOR_MAP);
  FlyTestAssert(FlyCborGetCount(aMapAB, sizeof(aMapAB), &count, &consumed) && count == 2 && consumed == 1);
  FlyTestAssert(FlyCborSkip(aMapAB, sizeof(aMapAB), &consumed) && consumed == sizeof(aMapAB));
  FlyTestAssert(FlyCborGetCount(aNested, sizeof(aNested), &count, NULL) && count == 3);
  FlyTestAssert(!FlyCborGetCount(aArray123 + 1, sizeof(aArray123) - 1, &count, NULL));

  FlyTestEnd();
}

/*-------------------------------------------------------------------------------------------------
  Helper: encode array of n zeros (or map of n pairs 0:0) into pBuf, return Len
-------------------------------------------------------------------------------------------------*/
static size_t TcCborPutN(uint8_t *pBuf, size_t size, flyCborType_t type, size_t n, size_t *pSum)
{
  flyCbor_t   cbor;
  size_t      i;
  size_t      sum;

  FlyCborInit(&cbor, pBuf, size);
  sum = FlyCborPutBegin(&cbor, type);
  for(i = 0; i < n; ++i)
  {
    sum += FlyCborPutUint(&cbor, 0);
    if(type == FLYCBOR_MAP)
      sum += FlyCborPutUint(&cbor, 0);
  }
  sum += FlyCborPutEnd(&cbor, type);
  if(pSum)
    *pSum = sum;
  return FlyCborLen(&cbor);
}

/*!------------------------------------------------------------------------------------------------
  Array/map headers are always shortest: 0, 23, 24, 255, 256, 65535, 65536 items
*///-----------------------------------------------------------------------------------------------
void TcCborHeaders(void)
{
  static const struct { size_t n; size_t hdrLen; uint8_t aHdr[5]; } aCase[] =
  {
    { 0,      1, { 0x80 } },
    { 23,     1, { 0x97 } },
    { 24,     2, { 0x98, 0x18 } },
    { 255,    2, { 0x98, 0xff } },
    { 256,    3, { 0x99, 0x01, 0x00 } },
    { 65535,  3, { 0x99, 0xff, 0xff } },
    { 65536,  5, { 0x9a, 0x00, 0x01, 0x00, 0x00 } },
  };
  size_t      bufSize = 2 * 65536 + 16;
  uint8_t    *pBuf    = FlyAlloc(bufSize);
  unsigned    i;
  size_t      len;
  size_t      sum;
  size_t      count;
  size_t      consumed;
  size_t      j;
  uint8_t     aHdr[5];

  FlyTestBegin();
  FlyTestAssert(pBuf);

  for(i = 0; i < NumElements(aCase); ++i)
  {
    // array
    len = TcCborPutN(pBuf, bufSize, FLYCBOR_ARRAY, aCase[i].n, &sum);
    FlyTestAssert(len == aCase[i].hdrLen + aCase[i].n);
    FlyTestAssert(sum == len);
    FlyTestAssert(memcmp(pBuf, aCase[i].aHdr, aCase[i].hdrLen) == 0);
    for(j = aCase[i].hdrLen; j < len; ++j)
      FlyTestAssert(pBuf[j] == 0);
    FlyTestAssert(FlyCborGetCount(pBuf, len, &count, &consumed) && count == aCase[i].n && consumed == aCase[i].hdrLen);
    FlyTestAssert(FlyCborSkip(pBuf, len, &consumed) && consumed == len);
    FlyTestAssert(TcCborPutN(NULL, 0, FLYCBOR_ARRAY, aCase[i].n, NULL) == len);

    // map, n pairs
    len = TcCborPutN(pBuf, bufSize, FLYCBOR_MAP, aCase[i].n, &sum);
    memcpy(aHdr, aCase[i].aHdr, sizeof(aHdr));
    aHdr[0] = (uint8_t)((aHdr[0] & 0x1f) | (FLYCBOR_MAP << 5));
    FlyTestAssert(len == aCase[i].hdrLen + 2 * aCase[i].n);
    FlyTestAssert(sum == len);
    FlyTestAssert(memcmp(pBuf, aHdr, aCase[i].hdrLen) == 0);
    FlyTestAssert(FlyCborGetCount(pBuf, len, &count, &consumed) && count == aCase[i].n);
    FlyTestAssert(FlyCborSkip(pBuf, len, &consumed) && consumed == len);
  }

  // exact-size buffer works (header grows only at PutEnd, never needs slack)
  len = TcCborPutN(NULL, 0, FLYCBOR_ARRAY, 300, NULL);
  FlyTestAssert(len == 303);
  FlyTestAssert(TcCborPutN(pBuf, len, FLYCBOR_ARRAY, 300, NULL) == len);
  FlyTestAssert(TcCborPutN(pBuf, len - 1, FLYCBOR_ARRAY, 300, NULL) == 0);

  FlyTestEnd();
  if(pBuf)
    FlyFree(pBuf);
}

/*!------------------------------------------------------------------------------------------------
  Nested containers that grow, so memmove of inner contents and later siblings is exercised
*///-----------------------------------------------------------------------------------------------
void TcCborNestedGrow(void)
{
  uint8_t     aBuf[1024];
  uint8_t     aSizeBuf[1];
  flyCbor_t   cbor;
  flyCbor_t   size;
  hFlyCbor_t  ah[2];
  size_t      len;
  size_t      off;
  size_t      count;
  size_t      consumed;
  size_t      sum[2] = { 0, 0 };
  unsigned    i;
  unsigned    k;
  uint64_t    u;

  FlyTestBegin();

  // { "a": [0..24], "b": { 0:"x" ... 24 pairs }, "c": [ [300 x 1], 7 ] } built twice: real & size-only
  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyCborInit(&size, NULL, 0);
  ah[0] = &cbor;
  ah[1] = &size;
  UNUSED(aSizeBuf);
  for(k = 0; k < 2; ++k)
  {
    sum[k] += FlyCborPutBegin(ah[k], FLYCBOR_MAP);
    sum[k] += FlyCborPutKey(ah[k], "a");
    sum[k] += FlyCborPutBegin(ah[k], FLYCBOR_ARRAY);
    for(i = 0; i < 25; ++i)
      sum[k] += FlyCborPutUint(ah[k], i);
    sum[k] += FlyCborPutEnd(ah[k], FLYCBOR_ARRAY);
    sum[k] += FlyCborPutKey(ah[k], "b");
    sum[k] += FlyCborPutBegin(ah[k], FLYCBOR_MAP);
    for(i = 0; i < 24; ++i)
    {
      sum[k] += FlyCborPutUint(ah[k], i);
      sum[k] += FlyCborPutKey(ah[k], "x");
    }
    sum[k] += FlyCborPutEnd(ah[k], FLYCBOR_MAP);
    sum[k] += FlyCborPutKey(ah[k], "c");
    sum[k] += FlyCborPutBegin(ah[k], FLYCBOR_ARRAY);
    sum[k] += FlyCborPutBegin(ah[k], FLYCBOR_ARRAY);
    for(i = 0; i < 300; ++i)
      sum[k] += FlyCborPutUint(ah[k], 1);
    sum[k] += FlyCborPutEnd(ah[k], FLYCBOR_ARRAY);
    sum[k] += FlyCborPutUint(ah[k], 7);
    sum[k] += FlyCborPutEnd(ah[k], FLYCBOR_ARRAY);
    sum[k] += FlyCborPutEnd(ah[k], FLYCBOR_MAP);
  }

  len = FlyCborLen(&cbor);
  FlyTestAssert(len != 0);
  FlyTestAssert(len == FlyCborLen(&size));
  FlyTestAssert(sum[0] == len && sum[1] == len);
  FlyTestAssert(FlyCborSkip(aBuf, len, &consumed) && consumed == len);

  // walk it
  off = 0;
  FlyTestAssert(FlyCborGetCount(&aBuf[off], len - off, &count, &consumed) && count == 3);
  off += consumed;
  FlyTestAssert(FlyCborSkip(&aBuf[off], len - off, &consumed) && consumed == 2);   // "a"
  off += consumed;
  FlyTestAssert(aBuf[off] == 0x98 && aBuf[off + 1] == 25);
  FlyTestAssert(FlyCborGetCount(&aBuf[off], len - off, &count, &consumed) && count == 25 && consumed == 2);
  off += consumed;
  for(i = 0; i < 25; ++i)
  {
    FlyTestAssert(FlyCborGetUint(&aBuf[off], len - off, &u, &consumed) && u == i);
    off += consumed;
  }
  off += 2;   // "b"
  FlyTestAssert(aBuf[off] == 0xb8 && aBuf[off + 1] == 24);
  FlyTestAssert(FlyCborSkip(&aBuf[off], len - off, &consumed));
  off += consumed;
  off += 2;   // "c"
  FlyTestAssert(aBuf[off] == 0x82 && aBuf[off + 1] == 0x99 && aBuf[off + 2] == 0x01 && aBuf[off + 3] == 0x2c);
  FlyTestAssert(FlyCborSkip(&aBuf[off + 1], len - off - 1, &consumed) && consumed == 303);
  off += 1 + consumed;
  FlyTestAssert(FlyCborGetUint(&aBuf[off], len - off, &u, &consumed) && u == 7);
  FlyTestAssert(off + consumed == len);

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Decode edge cases: non-shortest accepted, reserved/indefinite rejected, outputs untouched
*///-----------------------------------------------------------------------------------------------
void TcCborDecodeEdges(void)
{
  static const uint8_t aNonShortest[]  = { 0x1b, 0, 0, 0, 0, 0, 0, 0, 0x05 };    // 5 as uint64
  static const uint8_t aNintTooBig[]   = { 0x3b, 0x80, 0, 0, 0, 0, 0, 0, 0 };    // -2^63 - 1
  static const uint8_t aIndefArray[]   = { 0x9f, 0x01, 0xff };
  static const uint8_t aIndefText[]    = { 0x7f, 0x61, 0x61, 0xff };
  static const uint8_t aBreak[]        = { 0xff };
  static const uint8_t aBadSimple[]    = { 0xf8, 0x14 };                          // simple 20 in 2 bytes
  static const uint8_t aSimple32[]     = { 0xf8, 0x20 };
  static const uint8_t aSimple16[]     = { 0xf0 };
  static const uint8_t aUndef[]        = { 0xf7 };
  static const uint8_t aHalf[]         = { 0xf9, 0x3c, 0x00 };                    // 1.0
  static const uint8_t aFloatArr[]     = { 0x83, 0xf9, 0x3c, 0x00, 0xfa, 0x47, 0xc3, 0x50, 0x00,
                                           0xfb, 0x3f, 0xf1, 0x99, 0x99, 0x99, 0x99, 0x99, 0x9a };
  static const uint8_t aTrailing[]     = { 0x01, 0x02 };
  uint8_t     aReserved[1];
  unsigned    ai;
  uint64_t    u = 99;
  int64_t     n = 99;
  uint8_t     simple = 99;
  size_t      consumed = 99;
  size_t      count = 99;
  bool_t      f = 99;

  FlyTestBegin();

  FlyTestAssert(FlyCborGetUint(aNonShortest, sizeof(aNonShortest), &u, &consumed) && u == 5 && consumed == 9);
  FlyTestAssert(FlyCborGetUint(aNonShortest, sizeof(aNonShortest), &u, NULL));

  // reserved additional info 28-30 and indefinite 31, all major types
  for(ai = 28; ai <= 31; ++ai)
  {
    unsigned major;
    for(major = 0; major < 8; ++major)
    {
      aReserved[0] = (uint8_t)((major << 5) | ai);
      FlyTestAssert(FlyCborGetType(aReserved, 1) == FLYCBOR_INVALID);
      FlyTestAssert(!FlyCborIsCbor(aReserved, 1));
    }
  }

  // failure leaves outputs untouched
  u = 99; n = 99; consumed = 99;
  FlyTestAssert(!FlyCborGetNint(aNintTooBig, sizeof(aNintTooBig), &n, &consumed));
  FlyTestAssert(n == 99 && consumed == 99);
  FlyTestAssert(FlyCborIsCbor(aNintTooBig, sizeof(aNintTooBig)));       // well-formed, just too big
  FlyTestAssert(!FlyCborGetUint(aNintTooBig, sizeof(aNintTooBig), &u, &consumed));
  FlyTestAssert(u == 99 && consumed == 99);
  FlyTestAssert(!FlyCborGetCount(aIndefArray, sizeof(aIndefArray), &count, &consumed));
  FlyTestAssert(count == 99 && consumed == 99);
  FlyTestAssert(!FlyCborGetUint(aTrailing, 0, &u, &consumed));
  FlyTestAssert(!FlyCborGetUint(NULL, 5, &u, &consumed));
  FlyTestAssert(u == 99);

  FlyTestAssert(!FlyCborIsCbor(aIndefArray, sizeof(aIndefArray)));
  FlyTestAssert(!FlyCborIsCbor(aIndefText, sizeof(aIndefText)));
  FlyTestAssert(!FlyCborIsCbor(aBreak, sizeof(aBreak)));
  FlyTestAssert(!FlyCborIsCbor(aBadSimple, sizeof(aBadSimple)));
  FlyTestAssert(!FlyCborIsCbor(NULL, 0));
  FlyTestAssert(!FlyCborIsCbor(aTrailing, 0));

  // simple values
  FlyTestAssert(FlyCborGetSimple(aSimple32, sizeof(aSimple32), &simple, &consumed) && simple == 32 && consumed == 2);
  FlyTestAssert(FlyCborGetSimple(aSimple16, sizeof(aSimple16), &simple, &consumed) && simple == 16 && consumed == 1);
  FlyTestAssert(FlyCborGetSimple(aUndef, sizeof(aUndef), &simple, NULL) && simple == FLYCBOR_SIMPLE_UNDEFINED);
  FlyTestAssert(!FlyCborGetBool(aUndef, sizeof(aUndef), &f, NULL) && f == 99);

  // floats: type SIMPLE, not a simple value, still skipped
  simple = 99;
  FlyTestAssert(FlyCborGetType(aHalf, sizeof(aHalf)) == FLYCBOR_SIMPLE);
  FlyTestAssert(!FlyCborGetSimple(aHalf, sizeof(aHalf), &simple, NULL) && simple == 99);
  FlyTestAssert(FlyCborSkip(aHalf, sizeof(aHalf), &consumed) && consumed == 3);
  FlyTestAssert(FlyCborSkip(aFloatArr, sizeof(aFloatArr), &consumed) && consumed == sizeof(aFloatArr));
  FlyTestAssert(!FlyCborIsCbor(aHalf, 2));

  // trailing bytes are fine
  FlyTestAssert(FlyCborSkip(aTrailing, sizeof(aTrailing), &consumed) && consumed == 1);

  FlyTestEnd();
}

/*-------------------------------------------------------------------------------------------------
  Helper: encode the JSON fixture style data directly (no JSON) for truncation tests
-------------------------------------------------------------------------------------------------*/
static size_t TcCborSample(uint8_t *pBuf, size_t size)
{
  flyCbor_t   cbor;
  unsigned    i;

  FlyCborInit(&cbor, pBuf, size);
  FlyCborPutBegin(&cbor, FLYCBOR_MAP);
  FlyCborPutKey(&cbor, "num");
  FlyCborPutUint(&cbor, 1000000);
  FlyCborPutKey(&cbor, "neg");
  FlyCborPutNint(&cbor, -1000);
  FlyCborPutKey(&cbor, "bytes");
  FlyCborPutBytes(&cbor, (const uint8_t *)"\x00\x01\x02", 3);
  FlyCborPutKey(&cbor, "arr");
  FlyCborPutBegin(&cbor, FLYCBOR_ARRAY);
  for(i = 0; i < 30; ++i)
    FlyCborPutUint(&cbor, i * 10);
  FlyCborPutBegin(&cbor, FLYCBOR_MAP);
  FlyCborPutKey(&cbor, "t");
  FlyCborPutTag(&cbor, 1);
  FlyCborPutUint(&cbor, 1363896240);
  FlyCborPutEnd(&cbor, FLYCBOR_MAP);
  FlyCborPutNull(&cbor);
  FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);
  FlyCborPutKey(&cbor, "end");
  FlyCborPutBool(&cbor, TRUE);
  FlyCborPutEnd(&cbor, FLYCBOR_MAP);
  return FlyCborLen(&cbor);
}

/*!------------------------------------------------------------------------------------------------
  Every truncation of a valid item fails, and decoders never read past len
*///-----------------------------------------------------------------------------------------------
void TcCborTruncated(void)
{
  uint8_t     aBuf[256];
  uint8_t    *pCopy = NULL;
  size_t      len;
  size_t      i;
  size_t      consumed;
  uint64_t    u;
  const uint8_t *pData;
  size_t      dataLen;

  FlyTestBegin();

  len = TcCborSample(aBuf, sizeof(aBuf));
  FlyTestAssert(len > 0);
  FlyTestAssert(FlyCborSkip(aBuf, len, &consumed) && consumed == len);

  for(i = 0; i < len; ++i)
  {
    // copy to exact-size heap block so a sanitizer/valgrind would catch over-reads
    pCopy = FlyAlloc(i ? i : 1);
    FlyTestAssert(pCopy);
    memcpy(pCopy, aBuf, i);
    if(FlyCborIsCbor(pCopy, i))
    {
      FlyTestPrintf("truncated at %zu passed IsCbor\n", i);
      FlyTestFailed();
    }
    FlyFree(pCopy);
    pCopy = NULL;
  }

  // truncated heads and strings
  FlyTestAssert(!FlyCborGetUint((const uint8_t *)"\x19\x03", 2, &u, NULL));
  FlyTestAssert(FlyCborGetType((const uint8_t *)"\x19\x03", 2) == FLYCBOR_INVALID);
  FlyTestAssert(!FlyCborGetText((const uint8_t *)"\x63\x61\x62", 3, &pData, &dataLen, NULL));
  FlyTestAssert(FlyCborGetType((const uint8_t *)"\x63\x61\x62", 3) == FLYCBOR_INVALID);
  FlyTestAssert(!FlyCborGetBytes((const uint8_t *)"\x5a\xff\xff\xff\xff", 5, &pData, &dataLen, NULL));
  FlyTestAssert(!FlyCborIsCbor((const uint8_t *)"\x9b\xff\xff\xff\xff\xff\xff\xff\xff", 9));
  FlyTestAssert(!FlyCborIsCbor((const uint8_t *)"\xbb\xff\xff\xff\xff\xff\xff\xff\xff", 9));
  FlyTestAssert(!FlyCborIsCbor((const uint8_t *)"\xc1", 1));    // tag with no item

  FlyTestEnd();
  if(pCopy)
    FlyFree(pCopy);
}

/*!------------------------------------------------------------------------------------------------
  Overflow: Put returns 0, writes nothing past maxSize, encoder stays in error
*///-----------------------------------------------------------------------------------------------
void TcCborOverflow(void)
{
  uint8_t     aBuf[256];
  uint8_t     aGuard[256 + 16];
  flyCbor_t   cbor;
  size_t      full;
  size_t      size;
  size_t      len;
  size_t      i;

  FlyTestBegin();

  full = TcCborSample(aBuf, sizeof(aBuf));
  FlyTestAssert(full > 0 && full + 16 <= sizeof(aGuard));

  // every size smaller than needed fails cleanly, canary after maxSize intact
  for(size = 0; size < full; ++size)
  {
    memset(aGuard, 0xa5, sizeof(aGuard));
    len = TcCborSample(aGuard, size);
    FlyTestAssert(len == 0);
    for(i = size; i < sizeof(aGuard); ++i)
    {
      if(aGuard[i] != 0xa5)
      {
        FlyTestPrintf("size %zu, overrun at %zu\n", size, i);
        FlyTestFailed();
      }
    }
  }

  // exact size works
  memset(aGuard, 0xa5, sizeof(aGuard));
  FlyTestAssert(TcCborSample(aGuard, full) == full);
  FlyTestAssert(memcmp(aGuard, aBuf, full) == 0);
  FlyTestAssert(aGuard[full] == 0xa5);

  // after an overflow, everything fails, even things that would fit
  memset(aGuard, 0xa5, sizeof(aGuard));
  FlyCborInit(&cbor, aGuard, 4);
  FlyTestAssert(FlyCborPutUint(&cbor, 1) == 1);
  FlyTestAssert(FlyCborPutUint(&cbor, 1000000) == 0);
  FlyTestAssert(FlyCborPutUint(&cbor, 1) == 0);
  FlyTestAssert(FlyCborLen(&cbor) == 0);
  FlyTestAssert(aGuard[1] == 0xa5 && aGuard[4] == 0xa5);

  // maxSize 0 with a buffer is no room
  memset(aGuard, 0xa5, sizeof(aGuard));
  FlyCborInit(&cbor, aGuard, 0);
  FlyTestAssert(FlyCborPutNull(&cbor) == 0);
  FlyTestAssert(aGuard[0] == 0xa5);

  // PutEnd needs room to grow the header
  memset(aGuard, 0xa5, sizeof(aGuard));
  FlyCborInit(&cbor, aGuard, 25);
  FlyCborPutBegin(&cbor, FLYCBOR_ARRAY);
  for(i = 0; i < 24; ++i)
    FlyTestAssert(FlyCborPutUint(&cbor, 0) == 1);
  FlyTestAssert(FlyCborPutEnd(&cbor, FLYCBOR_ARRAY) == 0);
  FlyTestAssert(FlyCborLen(&cbor) == 0);
  FlyTestAssert(aGuard[25] == 0xa5);

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Map with odd # of items fails at PutEnd (soft error, not an assert)
*///-----------------------------------------------------------------------------------------------
void TcCborMapOdd(void)
{
  uint8_t     aBuf[32];
  flyCbor_t   cbor;

  FlyTestBegin();

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyCborPutBegin(&cbor, FLYCBOR_MAP);
  FlyCborPutKey(&cbor, "a");
  FlyCborPutUint(&cbor, 1);
  FlyCborPutKey(&cbor, "b");
  FlyTestAssert(FlyCborPutEnd(&cbor, FLYCBOR_MAP) == 0);
  FlyTestAssert(FlyCborLen(&cbor) == 0);
  FlyTestAssert(FlyCborPutNull(&cbor) == 0);

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Init on the stack (no heap), New/Free on the heap, IsHandle
*///-----------------------------------------------------------------------------------------------
void TcCborHandles(void)
{
  uint8_t     aBuf[8];
  uint8_t     aBuf2[8];
  flyCbor_t   cbor;
  hFlyCbor_t  hCbor;

  FlyTestBegin();

  FlyTestAssert(!FlyCborIsHandle(NULL));
  FlyTestAssert(!FlyCborInit(NULL, aBuf, sizeof(aBuf)));
  FlyTestAssert(FlyCborPutUint(NULL, 1) == 0);
  FlyTestAssert(FlyCborLen(NULL) == 0);

  FlyTestAssert(FlyCborInit(&cbor, aBuf, sizeof(aBuf)));
  FlyTestAssert(FlyCborIsHandle(&cbor));
  FlyTestAssert(FlyCborPutUint(&cbor, 500) == 3);

  hCbor = FlyCborNew(aBuf2, sizeof(aBuf2));
  FlyTestAssert(hCbor);
  FlyTestAssert(FlyCborIsHandle(hCbor));
  FlyTestAssert(FlyCborPutUint(hCbor, 500) == 3);
  FlyTestAssert(FlyCborLen(hCbor) == 3 && FlyCborLen(&cbor) == 3);
  FlyTestAssert(memcmp(aBuf, aBuf2, 3) == 0);
  FlyCborFree(hCbor);

  // size only from heap
  hCbor = FlyCborNew(NULL, 0);
  FlyTestAssert(hCbor);
  FlyTestAssert(FlyCborPutText(hCbor, (const uint8_t *)"hello world, this is more than 8 bytes", 38) == 40);
  FlyTestAssert(FlyCborLen(hCbor) == 40);
  FlyCborFree(hCbor);

  // Free on an Init'd encoder just invalidates it
  FlyCborFree(&cbor);
  FlyTestAssert(!FlyCborIsHandle(&cbor));
  FlyTestAssert(FlyCborPutUint(&cbor, 1) == 0);

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Size-only (pDst NULL) gives the same Len as a real encode
*///-----------------------------------------------------------------------------------------------
void TcCborSizeOnly(void)
{
  uint8_t     aBuf[256];
  size_t      len;

  FlyTestBegin();

  len = TcCborSample(aBuf, sizeof(aBuf));
  FlyTestAssert(len > 0);
  FlyTestAssert(TcCborSample(NULL, 0) == len);
  FlyTestAssert(TcCborSample(NULL, 1) == len);   // maxSize ignored if pDst NULL

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  UTF-8 validation of text (encode and decode)
*///-----------------------------------------------------------------------------------------------
void TcCborUtf8(void)
{
  static const char *aszBad[] =
  {
    "\x80",                 // lone continuation
    "\xc3",                 // truncated
    "\xc0\xaf",             // overlong '/'
    "\xe0\x80\xaf",         // overlong
    "\xed\xa0\x80",         // surrogate U+D800
    "\xf4\x90\x80\x80",     // > U+10FFFF
    "\xff",
    "abc\xe6\xb7",          // truncated at end
  };
  static const uint8_t aBadText[]  = { 0x62, 0xc3, 0x28 };
  static const uint8_t aBadBytes[] = { 0x42, 0xc3, 0x28 };
  uint8_t         aBuf[16];
  flyCbor_t       cbor;
  unsigned        i;
  const uint8_t  *pData = NULL;
  size_t          dataLen = 0;

  FlyTestBegin();

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  for(i = 0; i < NumElements(aszBad); ++i)
  {
    if(FlyCborPutText(&cbor, (const uint8_t *)aszBad[i], strlen(aszBad[i])) != 0)
    {
      FlyTestPrintf("bad UTF-8 %u accepted\n", i);
      FlyTestFailed();
    }
    FlyTestAssert(FlyCborPutKey(&cbor, aszBad[i]) == 0);
  }
  FlyTestAssert(FlyCborLen(&cbor) == 0);

  // rejected text doesn't put the encoder in error
  FlyTestAssert(FlyCborPutKey(&cbor, "\xe6\xb7\xb1\xe3\x81\x84") == 7);
  FlyTestAssert(FlyCborPutBytes(&cbor, (const uint8_t *)"\xff\xfe", 2) == 3);
  FlyTestAssert(FlyCborLen(&cbor) == 10);

  // decode
  FlyTestAssert(!FlyCborGetText(aBadText, sizeof(aBadText), &pData, &dataLen, NULL));
  FlyTestAssert(pData == NULL && dataLen == 0);
  FlyTestAssert(FlyCborIsCbor(aBadText, sizeof(aBadText)));    // well-formed, Skip doesn't check
  FlyTestAssert(FlyCborGetBytes(aBadBytes, sizeof(aBadBytes), &pData, &dataLen, NULL) && dataLen == 2);
  FlyTestAssert(FlyCborGetText(aBuf, 7, &pData, &dataLen, NULL) && dataLen == 6);

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Tags: RFC 8949 vectors, round trip and skip
*///-----------------------------------------------------------------------------------------------
void TcCborTag(void)
{
  // 1(1363896240)
  static const uint8_t aTag1[]  = { 0xc1, 0x1a, 0x51, 0x4b, 0x67, 0xb0 };
  // 23(h'01020304')
  static const uint8_t aTag23[] = { 0xd7, 0x44, 0x01, 0x02, 0x03, 0x04 };
  // 32("http://www.example.com")
  static const uint8_t aTag32[] = { 0xd8, 0x20, 0x76, 0x68, 0x74, 0x74, 0x70, 0x3a, 0x2f, 0x2f, 0x77,
                                    0x77, 0x77, 0x2e, 0x65, 0x78, 0x61, 0x6d, 0x70, 0x6c, 0x65, 0x2e,
                                    0x63, 0x6f, 0x6d };
  // [1(5), 6(7(8))] nested tags in array
  static const uint8_t aTagArr[] = { 0x82, 0xc1, 0x05, 0xc6, 0xc7, 0x08 };
  uint8_t         aBuf[32];
  flyCbor_t       cbor;
  uint64_t        tag;
  uint64_t        u;
  size_t          consumed;
  size_t          sum;
  const uint8_t  *pData;
  size_t          dataLen;

  FlyTestBegin();

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  sum  = FlyCborPutTag(&cbor, 1);
  sum += FlyCborPutUint(&cbor, 1363896240);
  FlyTestAssert(sum == FlyCborLen(&cbor));
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aTag1, sizeof(aTag1)));

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyCborPutTag(&cbor, 23);
  FlyCborPutBytes(&cbor, (const uint8_t *)"\x01\x02\x03\x04", 4);
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aTag23, sizeof(aTag23)));

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyCborPutTag(&cbor, 32);
  FlyCborPutKey(&cbor, "http://www.example.com");
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aTag32, sizeof(aTag32)));

  // tags don't count as items in an array
  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyCborPutBegin(&cbor, FLYCBOR_ARRAY);
  FlyCborPutTag(&cbor, 1);
  FlyCborPutUint(&cbor, 5);
  FlyCborPutTag(&cbor, 6);
  FlyCborPutTag(&cbor, 7);
  FlyCborPutUint(&cbor, 8);
  FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aTagArr, sizeof(aTagArr)));

  // decode
  FlyTestAssert(FlyCborGetType(aTag1, sizeof(aTag1)) == FLYCBOR_TAG);
  FlyTestAssert(FlyCborGetTag(aTag1, sizeof(aTag1), &tag, &consumed) && tag == 1 && consumed == 1);
  FlyTestAssert(FlyCborGetUint(&aTag1[consumed], sizeof(aTag1) - consumed, &u, NULL) && u == 1363896240);
  FlyTestAssert(FlyCborSkip(aTag1, sizeof(aTag1), &consumed) && consumed == sizeof(aTag1));
  FlyTestAssert(FlyCborGetTag(aTag32, sizeof(aTag32), &tag, &consumed) && tag == 32 && consumed == 2);
  FlyTestAssert(FlyCborGetText(&aTag32[consumed], sizeof(aTag32) - consumed, &pData, &dataLen, NULL));
  FlyTestAssert(dataLen == 22 && memcmp(pData, "http://www.example.com", 22) == 0);
  FlyTestAssert(FlyCborSkip(aTagArr, sizeof(aTagArr), &consumed) && consumed == sizeof(aTagArr));
  FlyTestAssert(!FlyCborGetTag(aTagArr, sizeof(aTagArr), &tag, NULL));

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Nesting depth: encoder allows FLYCBOR_MAX_LEVEL - 1, Skip allows FLYCBOR_MAX_LEVEL
*///-----------------------------------------------------------------------------------------------
void TcCborDepth(void)
{
  uint8_t     aBuf[FLYCBOR_MAX_LEVEL + 8];
  flyCbor_t   cbor;
  unsigned    i;
  size_t      consumed;

  FlyTestBegin();

  // deepest the encoder allows: MAX_LEVEL - 1 arrays, innermost holds 0
  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  for(i = 0; i < FLYCBOR_MAX_LEVEL - 1; ++i)
    FlyTestAssert(FlyCborPutBegin(&cbor, FLYCBOR_ARRAY) == 1);
  FlyCborPutUint(&cbor, 0);
  for(i = 0; i < FLYCBOR_MAX_LEVEL - 1; ++i)
    FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);
  FlyTestAssert(FlyCborLen(&cbor) == FLYCBOR_MAX_LEVEL);
  FlyTestAssert(FlyCborSkip(aBuf, FlyCborLen(&cbor), &consumed) && consumed == FLYCBOR_MAX_LEVEL);

  // MAX_LEVEL non-empty arrays decode, MAX_LEVEL + 1 do not
  memset(aBuf, 0x81, sizeof(aBuf));
  aBuf[FLYCBOR_MAX_LEVEL] = 0x00;
  FlyTestAssert(FlyCborSkip(aBuf, FLYCBOR_MAX_LEVEL + 1, &consumed) && consumed == FLYCBOR_MAX_LEVEL + 1);
  memset(aBuf, 0x81, sizeof(aBuf));
  aBuf[FLYCBOR_MAX_LEVEL + 1] = 0x00;
  FlyTestAssert(!FlyCborSkip(aBuf, FLYCBOR_MAX_LEVEL + 2, &consumed));

  // empty arrays don't use the stack
  memset(aBuf, 0x80, sizeof(aBuf));
  aBuf[0] = 0x98;
  aBuf[1] = (uint8_t)(sizeof(aBuf) - 2);
  FlyTestAssert(FlyCborSkip(aBuf, sizeof(aBuf), &consumed) && consumed == sizeof(aBuf));

  FlyTestEnd();
}

#if FLYCBOR_CFG_FLOAT
/*!------------------------------------------------------------------------------------------------
  RFC 8949 float vectors (only if FLYCBOR_CFG_FLOAT)
*///-----------------------------------------------------------------------------------------------
void TcCborFloat(void)
{
  const struct { double d; const uint8_t *p; size_t len; } aVec[] =
  {
    { 0.0,            V(0xf9, 0x00, 0x00) },
    { -0.0,           V(0xf9, 0x80, 0x00) },
    { 1.0,            V(0xf9, 0x3c, 0x00) },
    { 1.1,            V(0xfb, 0x3f, 0xf1, 0x99, 0x99, 0x99, 0x99, 0x99, 0x9a) },
    { 1.5,            V(0xf9, 0x3e, 0x00) },
    { 65504.0,        V(0xf9, 0x7b, 0xff) },
    { 100000.0,       V(0xfa, 0x47, 0xc3, 0x50, 0x00) },
    { 3.4028234663852886e+38, V(0xfa, 0x7f, 0x7f, 0xff, 0xff) },
    { 1.0e+300,       V(0xfb, 0x7e, 0x37, 0xe4, 0x3c, 0x88, 0x00, 0x75, 0x9c) },
    { 5.960464477539063e-8, V(0xf9, 0x00, 0x01) },
    { 0.00006103515625, V(0xf9, 0x04, 0x00) },
    { -4.0,           V(0xf9, 0xc4, 0x00) },
    { -4.1,           V(0xfb, 0xc0, 0x10, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66) },
  };
  static const uint8_t aInf[]  = { 0xf9, 0x7c, 0x00 };
  static const uint8_t aNInf[] = { 0xfa, 0xff, 0x80, 0x00, 0x00 };
  static const uint8_t aNan[]  = { 0xf9, 0x7e, 0x00 };
  static const uint8_t aExp11[] = { 0xfb, 0x3f, 0xf1, 0x99, 0x99, 0x99, 0x99, 0x99, 0x9a };
  uint8_t     aBuf[16];
  flyCbor_t   cbor;
  unsigned    i;
  double      d;
  size_t      consumed;

  FlyTestBegin();

  for(i = 0; i < NumElements(aVec); ++i)
  {
    FlyTestAssert(FlyCborGetFloat(aVec[i].p, aVec[i].len, &d, &consumed) && consumed == aVec[i].len);
    if(d != aVec[i].d || (d == 0.0 && memcmp(&d, &aVec[i].d, sizeof(d)) != 0))
    {
      FlyTestPrintf("float %u: got %.17g, expected %.17g\n", i, d, aVec[i].d);
      FlyTestFailed();
    }
  }
  FlyTestAssert(FlyCborGetFloat(aInf, sizeof(aInf), &d, NULL) && d > 1e308);
  FlyTestAssert(FlyCborGetFloat(aNInf, sizeof(aNInf), &d, NULL) && d < -1e308);
  FlyTestAssert(FlyCborGetFloat(aNan, sizeof(aNan), &d, NULL) && d != d);
  FlyTestAssert(!FlyCborGetFloat((const uint8_t *)"\xf5", 1, &d, NULL));
  FlyTestAssert(!FlyCborGetFloat((const uint8_t *)"\x01", 1, &d, NULL));

  FlyCborInit(&cbor, aBuf, sizeof(aBuf));
  FlyTestAssert(FlyCborPutFloat(&cbor, 1.1) == 9);
  FlyTestAssert(TcCborCmp(aBuf, FlyCborLen(&cbor), aExp11, sizeof(aExp11)));

  FlyTestEnd();
}
#endif

/*-------------------------------------------------------------------------------------------------
  JSON value to CBOR, using only FlyJson input functions. Strings are copied raw (JSON escapes are
  NOT decoded), so they round trip exactly.
-------------------------------------------------------------------------------------------------*/
static bool_t TcJsonToCbor(hFlyCbor_t hCbor, const char *szValue, flyJsonType_t type)
{
  const char     *szKey;
  const char     *szElem;
  flyJsonType_t   elemType;
  size_t          count;
  size_t          i;
  long            number;
  bool_t          fOk = TRUE;

  switch(type)
  {
    case FLYJSON_OBJ:
      count = FlyJsonGetCount(szValue);
      FlyCborPutBegin(hCbor, FLYCBOR_MAP);
      for(i = 0; fOk && i < count; ++i)
      {
        szKey = FlyJsonGetKey(szValue, i);
        if(!szKey)
          return FALSE;
        if(!FlyCborPutText(hCbor, (const uint8_t *)szKey + 1, FlyJsonStrLen(szKey)))
          return FALSE;
        szElem = FlyJsonGetValuePtr(szKey, &elemType);
        if(!szElem)
          return FALSE;
        fOk = TcJsonToCbor(hCbor, szElem, elemType);
      }
      FlyCborPutEnd(hCbor, FLYCBOR_MAP);
    break;

    case FLYJSON_ARRAY:
      count = FlyJsonGetCount(szValue);
      FlyCborPutBegin(hCbor, FLYCBOR_ARRAY);
      for(i = 0; fOk && i < count; ++i)
      {
        szElem = FlyJsonGetScalar(szValue, i, &elemType);
        if(!szElem)
          return FALSE;
        fOk = TcJsonToCbor(hCbor, szElem, elemType);
      }
      FlyCborPutEnd(hCbor, FLYCBOR_ARRAY);
    break;

    case FLYJSON_NUMBER:
      number = FlyJsonGetNumber(szValue);
      if(number >= 0)
        fOk = FlyCborPutUint(hCbor, (uint64_t)number) ? TRUE : FALSE;
      else
        fOk = FlyCborPutNint(hCbor, (int64_t)number) ? TRUE : FALSE;
    break;

    case FLYJSON_STRING:
      // FlyCborPutText() returns 0 only on error (an empty string is 1 byte, 0x60)
      fOk = FlyCborPutText(hCbor, (const uint8_t *)szValue + 1, FlyJsonStrLen(szValue)) ? TRUE : FALSE;
    break;

    case FLYJSON_BOOL:
      fOk = FlyCborPutBool(hCbor, FlyJsonGetBool(szValue)) ? TRUE : FALSE;
    break;

    case FLYJSON_NULL:
      fOk = FlyCborPutNull(hCbor) ? TRUE : FALSE;
    break;

    default:
      fOk = FALSE;
    break;
  }

  return fOk;
}

/*-------------------------------------------------------------------------------------------------
  Helper: copy CBOR text to a new '\0' terminated string. Caller must FlyFree()
-------------------------------------------------------------------------------------------------*/
static char * TcCborTextDup(const uint8_t *pCbor, size_t len, size_t *pConsumed)
{
  const uint8_t  *pText;
  size_t          textLen;
  char           *sz = NULL;

  if(FlyCborGetText(pCbor, len, &pText, &textLen, pConsumed))
  {
    sz = FlyAlloc(textLen + 1);
    if(sz)
    {
      memcpy(sz, pText, textLen);
      sz[textLen] = '\0';
    }
  }
  return sz;
}

/*-------------------------------------------------------------------------------------------------
  CBOR item to JSON, using FlyCbor decode and FlyJson output. szKey is NULL for array elements or
  top level. Returns FALSE if CBOR can't be expressed in FlyJson (e.g. bytes, tags, non-text keys)
-------------------------------------------------------------------------------------------------*/
static bool_t TcCborToJson(hFlyJson_t hJson, const char *szKey, const uint8_t *pCbor, size_t len, size_t *pConsumed)
{
  flyCborType_t   type;
  flyJsonType_t   jsonType;
  size_t          consumed  = 0;
  size_t          used;
  size_t          count;
  size_t          i;
  uint64_t        u;
  int64_t         n;
  long            number;
  bool_t          f;
  char           *sz;
  bool_t          fOk = TRUE;

  type = FlyCborGetType(pCbor, len);
  switch(type)
  {
    case FLYCBOR_UINT:
    case FLYCBOR_NINT:
      if(type == FLYCBOR_UINT)
      {
        if(!FlyCborGetUint(pCbor, len, &u, &consumed) || u > (uint64_t)LONG_MAX)
          return FALSE;
        number = (long)u;
      }
      else
      {
        if(!FlyCborGetNint(pCbor, len, &n, &consumed) || n < LONG_MIN)
          return FALSE;
        number = (long)n;
      }
      if(szKey)
        FlyJsonPut(hJson, szKey, FLYJSON_NUMBER, &number);
      else
        FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &number);
    break;

    case FLYCBOR_TEXT:
      sz = TcCborTextDup(pCbor, len, &consumed);
      if(!sz)
        return FALSE;
      if(szKey)
        FlyJsonPut(hJson, szKey, FLYJSON_STRING, sz);
      else
        FlyJsonPutScalar(hJson, FLYJSON_STRING, sz);
      FlyFree(sz);
    break;

    case FLYCBOR_SIMPLE:
      if(FlyCborGetBool(pCbor, len, &f, &consumed))
      {
        if(szKey)
          FlyJsonPut(hJson, szKey, FLYJSON_BOOL, &f);
        else
          FlyJsonPutScalar(hJson, FLYJSON_BOOL, &f);
      }
      else if(FlyCborIsNull(pCbor, len))
      {
        consumed = 1;
        if(szKey)
          FlyJsonPut(hJson, szKey, FLYJSON_NULL, NULL);
        else
          FlyJsonPutScalar(hJson, FLYJSON_NULL, NULL);
      }
      else
        return FALSE;
    break;

    case FLYCBOR_ARRAY:
    case FLYCBOR_MAP:
      if(!FlyCborGetCount(pCbor, len, &count, &consumed))
        return FALSE;
      jsonType = (type == FLYCBOR_ARRAY) ? FLYJSON_ARRAY : FLYJSON_OBJ;
      if(szKey)
        FlyJsonPut(hJson, szKey, jsonType, NULL);
      else
        FlyJsonPutBegin(hJson, jsonType);
      for(i = 0; fOk && i < count; ++i)
      {
        if(type == FLYCBOR_ARRAY)
          fOk = TcCborToJson(hJson, NULL, &pCbor[consumed], len - consumed, &used);
        else
        {
          sz = TcCborTextDup(&pCbor[consumed], len - consumed, &used);
          if(!sz)
            return FALSE;
          consumed += used;
          fOk = TcCborToJson(hJson, sz, &pCbor[consumed], len - consumed, &used);
          FlyFree(sz);
        }
        consumed += used;
      }
      FlyJsonPutEnd(hJson, jsonType);
    break;

    default:
      fOk = FALSE;
    break;
  }

  if(pConsumed)
    *pConsumed = consumed;
  return fOk;
}

/*-------------------------------------------------------------------------------------------------
  Structural compare of 2 JSON values with FlyJson input functions. Strings are compared raw.
-------------------------------------------------------------------------------------------------*/
static bool_t TcJsonCmp(const char *szA, flyJsonType_t typeA, const char *szB, flyJsonType_t typeB)
{
  const char     *szKeyA;
  const char     *szKeyB;
  const char     *szValA;
  const char     *szValB;
  flyJsonType_t   tA;
  flyJsonType_t   tB;
  size_t          count;
  size_t          i;
  size_t          lenA;

  if(typeA != typeB)
    return FALSE;

  switch(typeA)
  {
    case FLYJSON_OBJ:
    case FLYJSON_ARRAY:
      count = FlyJsonGetCount(szA);
      if(count != FlyJsonGetCount(szB))
        return FALSE;
      for(i = 0; i < count; ++i)
      {
        if(typeA == FLYJSON_OBJ)
        {
          szKeyA = FlyJsonGetKey(szA, i);
          szKeyB = FlyJsonGetKey(szB, i);
          if(!szKeyA || !szKeyB)
            return FALSE;
          lenA = FlyJsonStrLen(szKeyA);
          if(lenA != FlyJsonStrLen(szKeyB) || memcmp(szKeyA, szKeyB, lenA + 2) != 0)
            return FALSE;
          szValA = FlyJsonGetValuePtr(szKeyA, &tA);
          szValB = FlyJsonGetValuePtr(szKeyB, &tB);
        }
        else
        {
          szValA = FlyJsonGetScalar(szA, i, &tA);
          szValB = FlyJsonGetScalar(szB, i, &tB);
        }
        if(!szValA || !szValB || !TcJsonCmp(szValA, tA, szValB, tB))
          return FALSE;
      }
    break;

    case FLYJSON_NUMBER:
      if(FlyJsonGetNumber(szA) != FlyJsonGetNumber(szB))
        return FALSE;
    break;

    case FLYJSON_STRING:
      lenA = FlyJsonStrLen(szA);
      if(lenA != FlyJsonStrLen(szB) || memcmp(szA, szB, lenA + 2) != 0)
        return FALSE;
    break;

    case FLYJSON_BOOL:
      if(FlyJsonGetBool(szA) != FlyJsonGetBool(szB))
        return FALSE;
    break;

    case FLYJSON_NULL:
    break;

    default:
      return FALSE;
  }

  return TRUE;
}

/*-------------------------------------------------------------------------------------------------
  Type of the top-level JSON value (object or array)
-------------------------------------------------------------------------------------------------*/
static flyJsonType_t TcJsonTopType(const char *szJson)
{
  const char *szObj = FlyJsonGetObj(szJson);
  if(!szObj)
    return FLYJSON_INVALID;
  return (*szObj == '{') ? FLYJSON_OBJ : FLYJSON_ARRAY;
}

/*-------------------------------------------------------------------------------------------------
  JSON -> CBOR -> JSON. Returns TRUE if round trip is structurally the same. Optionally returns
  the CBOR and the new JSON (caller must FlyFree() both).
-------------------------------------------------------------------------------------------------*/
static bool_t TcJsonRoundTrip(const char *szJson, uint8_t **ppCbor, size_t *pCborLen, char **pszJsonOut)
{
  flyCbor_t       cborSize;
  hFlyCbor_t      hCbor     = NULL;
  hFlyJson_t      hJson     = NULL;
  uint8_t        *pCbor     = NULL;
  char           *szOut     = NULL;
  size_t          cborLen   = 0;
  size_t          outSize;
  size_t          consumed;
  const char     *szObj;
  flyJsonType_t   type;
  bool_t          fOk       = FALSE;

  szObj = FlyJsonGetObj(szJson);
  type  = TcJsonTopType(szJson);
  if(!szObj)
  {
    FlyTestPrintf("  not JSON (top level must be object or array)\n");
    goto Done;
  }

  // pass 1: size only, stack encoder (no heap)
  FlyCborInit(&cborSize, NULL, 0);
  if(!TcJsonToCbor(&cborSize, szObj, type) || FlyCborLen(&cborSize) == 0)
  {
    FlyTestPrintf("  JSON to CBOR (size) failed\n");
    goto Done;
  }
  cborLen = FlyCborLen(&cborSize);

  // pass 2: exact size buffer, heap encoder
  pCbor = FlyAlloc(cborLen);
  hCbor = FlyCborNew(pCbor, cborLen);
  if(!pCbor || !hCbor)
    goto Done;
  if(!TcJsonToCbor(hCbor, szObj, type) || FlyCborLen(hCbor) != cborLen)
  {
    FlyTestPrintf("  JSON to CBOR failed, len %zu, expected %zu\n", FlyCborLen(hCbor), cborLen);
    goto Done;
  }
  if(!FlyCborIsCbor(pCbor, cborLen) || !FlyCborSkip(pCbor, cborLen, &consumed) || consumed != cborLen)
  {
    FlyTestPrintf("  CBOR not well-formed\n");
    goto Done;
  }

  // CBOR back to compact JSON. FlyJson doesn't bound its output, so be generous
  outSize = 2 * strlen(szJson) + 64;
  szOut = FlyAlloc(outSize);
  if(!szOut)
    goto Done;
  hJson = FlyJsonNew(szOut, outSize, FALSE);
  if(!hJson)
    goto Done;
  if(!TcCborToJson(hJson, NULL, pCbor, cborLen, &consumed) || consumed != cborLen)
  {
    FlyTestPrintf("  CBOR to JSON failed\n");
    goto Done;
  }

  if(!TcJsonCmp(szObj, type, FlyJsonGetObj(szOut), TcJsonTopType(szOut)))
  {
    FlyTestPrintf("  JSON compare failed. Output JSON:\n%s\n", szOut);
    goto Done;
  }
  fOk = TRUE;

Done:
  if(hJson)
    FlyJsonFree(hJson);
  if(hCbor)
    FlyCborFree(hCbor);
  if(fOk && ppCbor)
  {
    *ppCbor = pCbor;
    pCbor = NULL;
  }
  if(fOk && pCborLen)
    *pCborLen = cborLen;
  if(fOk && pszJsonOut)
  {
    *pszJsonOut = szOut;
    szOut = NULL;
  }
  if(pCbor)
    FlyFree(pCbor);
  if(szOut)
    FlyFree(szOut);
  return fOk;
}


/* Integers in the rich document, covering 1/2/3/5/9-byte headers */
static const uint64_t m_aRichUint[] = {
  0ULL, 23ULL, 24ULL, 255ULL, 256ULL, 65535ULL, 65536ULL,
  0xffffffffULL, 0x100000000ULL, 18446744073709551615ULL
};
static const size_t m_aRichUintHdr[] = { 1, 1, 2, 2, 3, 3, 5, 5, 9, 9 };
static const int64_t m_aRichNint[] = {
  -1, -24, -25, -256, -257, -65536, -65537, INT64_MIN
};
static const size_t m_aRichNintHdr[] = { 1, 1, 2, 2, 3, 3, 5, 9 };
static const uint8_t m_aRichBin[] = { 0x00, 0xff, 0x7f, 0x80 };
static const char    m_szRichUtf8Key[] = "\xe6\xb7\xb1\xe3\x81\x84";
static const char    m_szRichUtf8Val[] = "caf\xc3\xa9 \xf0\x9f\x98\x80";

/*-------------------------------------------------------------------------------------------------
  Copy one CBOR item to an encoder using only the public FlyCbor API
-------------------------------------------------------------------------------------------------*/
static bool_t TcCborCopy(hFlyCbor_t hDst, const uint8_t *p, size_t len, size_t *pConsumed)
{
  flyCborType_t   type;
  size_t          consumed = 0;
  size_t          used;
  size_t          count;
  size_t          i;
  uint64_t        u;
  int64_t         n;
  uint8_t         simple;
  const uint8_t  *pData;
  size_t          dataLen;
#if FLYCBOR_CFG_FLOAT
  double          d;
#endif

  type = FlyCborGetType(p, len);
  switch(type)
  {
    case FLYCBOR_UINT:
      if(!FlyCborGetUint(p, len, &u, &consumed) || !FlyCborPutUint(hDst, u))
        return FALSE;
    break;
    case FLYCBOR_NINT:
      if(!FlyCborGetNint(p, len, &n, &consumed) || !FlyCborPutNint(hDst, n))
        return FALSE;
    break;
    case FLYCBOR_BYTES:
      if(!FlyCborGetBytes(p, len, &pData, &dataLen, &consumed) || !FlyCborPutBytes(hDst, pData, dataLen))
        return FALSE;
    break;
    case FLYCBOR_TEXT:
      if(!FlyCborGetText(p, len, &pData, &dataLen, &consumed) || !FlyCborPutText(hDst, pData, dataLen))
        return FALSE;
    break;
    case FLYCBOR_ARRAY:
    case FLYCBOR_MAP:
      if(!FlyCborGetCount(p, len, &count, &consumed))
        return FALSE;
      if(!FlyCborPutBegin(hDst, type))
        return FALSE;
      for(i = 0; i < (type == FLYCBOR_MAP ? count * 2 : count); ++i)
      {
        if(!TcCborCopy(hDst, p + consumed, len - consumed, &used))
          return FALSE;
        consumed += used;
      }
      FlyCborPutEnd(hDst, type);
      if(FlyCborLen(hDst) == 0)
        return FALSE;
    break;
    case FLYCBOR_TAG:
      if(!FlyCborGetTag(p, len, &u, &consumed) || !FlyCborPutTag(hDst, u))
        return FALSE;
      if(!TcCborCopy(hDst, p + consumed, len - consumed, &used))
        return FALSE;
      consumed += used;
    break;
    case FLYCBOR_SIMPLE:
#if FLYCBOR_CFG_FLOAT
      if(FlyCborGetFloat(p, len, &d, &consumed))
      {
        if(!FlyCborPutFloat(hDst, d))
          return FALSE;
        break;
      }
#endif
      if(!FlyCborGetSimple(p, len, &simple, &consumed) || !FlyCborPutSimple(hDst, simple))
        return FALSE;
    break;
    default:
      return FALSE;
  }

  if(pConsumed)
    *pConsumed = consumed;
  return TRUE;
}

/*-------------------------------------------------------------------------------------------------
  Encode a rich document: mixed nesting, all integer header sizes, UTF-8, bytes, simples, tags,
  and containers large enough that PutEnd grows the header at two nesting levels.
-------------------------------------------------------------------------------------------------*/
static size_t TcCborPutRich(hFlyCbor_t h)
{
  unsigned  i;

  FlyCborPutBegin(h, FLYCBOR_ARRAY);

  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);

  FlyCborPutBegin(h, FLYCBOR_MAP);
  FlyCborPutEnd(h, FLYCBOR_MAP);

  FlyCborPutBegin(h, FLYCBOR_MAP);
  FlyCborPutKey(h, "uints");
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  for(i = 0; i < NumElements(m_aRichUint); ++i)
    FlyCborPutUint(h, m_aRichUint[i]);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);

  FlyCborPutKey(h, "nints");
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  for(i = 0; i < NumElements(m_aRichNint); ++i)
    FlyCborPutNint(h, m_aRichNint[i]);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);

  FlyCborPutKey(h, m_szRichUtf8Key);
  FlyCborPutText(h, (const uint8_t *)m_szRichUtf8Val, strlen(m_szRichUtf8Val));
  FlyCborPutKey(h, "");
  FlyCborPutText(h, (const uint8_t *)"", 0);

  FlyCborPutKey(h, "bin");
  FlyCborPutBytes(h, m_aRichBin, sizeof(m_aRichBin));
  FlyCborPutKey(h, "emptyBin");
  FlyCborPutBytes(h, NULL, 0);

  FlyCborPutKey(h, "flags");
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutBool(h, TRUE);
  FlyCborPutBool(h, FALSE);
  FlyCborPutNull(h);
  FlyCborPutSimple(h, FLYCBOR_SIMPLE_UNDEFINED);
  FlyCborPutSimple(h, 0);
  FlyCborPutSimple(h, 32);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);

  FlyCborPutKey(h, "tagged");
  FlyCborPutTag(h, 1);
  FlyCborPutUint(h, 1363896240ULL);

  FlyCborPutKey(h, "tagArr");
  FlyCborPutTag(h, 32);
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutUint(h, 1);
  FlyCborPutUint(h, 2);
  FlyCborPutUint(h, 3);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);

  FlyCborPutKey(h, "tagMap");
  FlyCborPutTag(h, 55799);
  FlyCborPutBegin(h, FLYCBOR_MAP);
  FlyCborPutKey(h, "k");
  FlyCborPutBool(h, TRUE);
  FlyCborPutEnd(h, FLYCBOR_MAP);

  FlyCborPutKey(h, "inner");
  FlyCborPutBegin(h, FLYCBOR_MAP);
  FlyCborPutKey(h, "arr");
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutBegin(h, FLYCBOR_MAP);
  FlyCborPutKey(h, "x");
  FlyCborPutUint(h, 1);
  FlyCborPutEnd(h, FLYCBOR_MAP);
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutUint(h, 2);
  FlyCborPutUint(h, 3);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);
  FlyCborPutBegin(h, FLYCBOR_MAP);
  FlyCborPutEnd(h, FLYCBOR_MAP);
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);
  FlyCborPutEnd(h, FLYCBOR_MAP);

  // 25 items: PutEnd grows the header (2 bytes)
  FlyCborPutKey(h, "big");
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  for(i = 0; i < 25; ++i)
    FlyCborPutUint(h, i);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);

#if FLYCBOR_CFG_FLOAT
  FlyCborPutKey(h, "floats");
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutFloat(h, 0.0);
  FlyCborPutFloat(h, -0.0);
  FlyCborPutFloat(h, 1.1);
  FlyCborPutFloat(h, 1.0e300);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);
#endif
  FlyCborPutEnd(h, FLYCBOR_MAP);

  // arrays-in-arrays, maps-in-arrays: [[{"a":1}], [[{}]], []]
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutBegin(h, FLYCBOR_MAP);
  FlyCborPutKey(h, "a");
  FlyCborPutUint(h, 1);
  FlyCborPutEnd(h, FLYCBOR_MAP);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutBegin(h, FLYCBOR_MAP);
  FlyCborPutEnd(h, FLYCBOR_MAP);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);
  FlyCborPutEnd(h, FLYCBOR_ARRAY);

  // 30 maps: PutEnd grows the header at this nesting level too
  FlyCborPutBegin(h, FLYCBOR_ARRAY);
  for(i = 0; i < 30; ++i)
  {
    FlyCborPutBegin(h, FLYCBOR_MAP);
    FlyCborPutKey(h, "i");
    FlyCborPutUint(h, i);
    FlyCborPutEnd(h, FLYCBOR_MAP);
  }
  FlyCborPutEnd(h, FLYCBOR_ARRAY);

  FlyCborPutEnd(h, FLYCBOR_ARRAY);
  return FlyCborLen(h);
}

/*-------------------------------------------------------------------------------------------------
  Consume a text key, advance *pOff to the value. Returns FALSE if the key doesn't match.
-------------------------------------------------------------------------------------------------*/
static bool_t TcCborExpectKey(const uint8_t *p, size_t len, const char *szKey, size_t *pOff)
{
  const uint8_t  *pText;
  size_t          textLen;
  size_t          consumed;

  if(!FlyCborGetText(p + *pOff, len - *pOff, &pText, &textLen, &consumed))
    return FALSE;
  if(textLen != strlen(szKey) || memcmp(pText, szKey, textLen) != 0)
    return FALSE;
  *pOff += consumed;
  return TRUE;
}

/*-------------------------------------------------------------------------------------------------
  Structural walk of the rich document. Returns TRUE if everything matches.
-------------------------------------------------------------------------------------------------*/
static bool_t TcCborCheckRich(const uint8_t *p, size_t len)
{
  size_t          off = 0;
  size_t          consumed;
  size_t          used;
  size_t          count;
  size_t          count2;
  size_t          i;
  size_t          mapOff;
  size_t          mapLen;
  size_t          skipSum;
  uint64_t        u;
  uint64_t        tag;
  int64_t         n;
  bool_t          f;
  uint8_t         simple;
  const uint8_t  *pData;
  size_t          dataLen;
  flyCborType_t   type;
#if FLYCBOR_CFG_FLOAT
  double          d;
  static const double aExp[] = { 0.0, -0.0, 1.1, 1.0e300 };
#endif

  if(!FlyCborIsCbor(p, len) || !FlyCborSkip(p, len, &consumed) || consumed != len)
    return FALSE;
  if(FlyCborGetType(p, len) != FLYCBOR_ARRAY)
    return FALSE;
  if(!FlyCborGetCount(p, len, &count, &consumed) || count != 5 || consumed != 1)
    return FALSE;
  off = consumed;

  // Skip each top-level item; the sum must be the whole document
  skipSum = 1;
  used = off;
  for(i = 0; i < 5; ++i)
  {
    if(!FlyCborSkip(p + used, len - used, &consumed))
      return FALSE;
    skipSum += consumed;
    used += consumed;
  }
  if(skipSum != len)
    return FALSE;

  // [0] empty array
  if(FlyCborGetType(p + off, len - off) != FLYCBOR_ARRAY)
    return FALSE;
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 0 || consumed != 1)
    return FALSE;
  if(!FlyCborSkip(p + off, len - off, &used) || used != 1)
    return FALSE;
  off += used;

  // [1] empty map
  if(FlyCborGetType(p + off, len - off) != FLYCBOR_MAP)
    return FALSE;
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 0)
    return FALSE;
  if(!FlyCborSkip(p + off, len - off, &used) || used != 1)
    return FALSE;
  off += used;

  // [2] rich map — Skip the whole map, then walk it
  mapOff = off;
  if(FlyCborGetType(p + off, len - off) != FLYCBOR_MAP)
    return FALSE;
#if FLYCBOR_CFG_FLOAT
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 13)
#else
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 12)
#endif
    return FALSE;
  if(!FlyCborSkip(p + off, len - off, &mapLen))
    return FALSE;

  // Skip over every key/value pair (mixed items) and land on the next top-level item
  used = consumed;
  for(i = 0; i < count * 2; ++i)
  {
    if(!FlyCborSkip(p + mapOff + used, mapLen - used, &consumed))
      return FALSE;
    used += consumed;
  }
  if(used != mapLen)
    return FALSE;

  off = mapOff;
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed))
    return FALSE;
  off += consumed;

  if(!TcCborExpectKey(p, len, "uints", &off))
    return FALSE;
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != NumElements(m_aRichUint))
    return FALSE;
  off += consumed;
  for(i = 0; i < count2; ++i)
  {
    if(!FlyCborGetUint(p + off, len - off, &u, &consumed) || u != m_aRichUint[i])
      return FALSE;
    if(consumed != m_aRichUintHdr[i])
      return FALSE;
    off += consumed;
  }

  if(!TcCborExpectKey(p, len, "nints", &off))
    return FALSE;
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != NumElements(m_aRichNint))
    return FALSE;
  off += consumed;
  for(i = 0; i < count2; ++i)
  {
    if(!FlyCborGetNint(p + off, len - off, &n, &consumed) || n != m_aRichNint[i])
      return FALSE;
    if(consumed != m_aRichNintHdr[i])
      return FALSE;
    off += consumed;
  }

  if(!TcCborExpectKey(p, len, m_szRichUtf8Key, &off))
    return FALSE;
  if(!FlyCborGetText(p + off, len - off, &pData, &dataLen, &consumed))
    return FALSE;
  if(dataLen != strlen(m_szRichUtf8Val) || memcmp(pData, m_szRichUtf8Val, dataLen) != 0)
    return FALSE;
  off += consumed;

  if(!TcCborExpectKey(p, len, "", &off))
    return FALSE;
  if(!FlyCborGetText(p + off, len - off, &pData, &dataLen, &consumed) || dataLen != 0)
    return FALSE;
  off += consumed;

  if(!TcCborExpectKey(p, len, "bin", &off))
    return FALSE;
  if(!FlyCborGetBytes(p + off, len - off, &pData, &dataLen, &consumed))
    return FALSE;
  if(dataLen != sizeof(m_aRichBin) || memcmp(pData, m_aRichBin, dataLen) != 0)
    return FALSE;
  off += consumed;

  if(!TcCborExpectKey(p, len, "emptyBin", &off))
    return FALSE;
  if(!FlyCborGetBytes(p + off, len - off, &pData, &dataLen, &consumed) || dataLen != 0)
    return FALSE;
  off += consumed;

  if(!TcCborExpectKey(p, len, "flags", &off))
    return FALSE;
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != 6)
    return FALSE;
  off += consumed;
  if(!FlyCborGetBool(p + off, len - off, &f, &consumed) || f != TRUE)
    return FALSE;
  off += consumed;
  if(!FlyCborGetBool(p + off, len - off, &f, &consumed) || f != FALSE)
    return FALSE;
  off += consumed;
  if(!FlyCborIsNull(p + off, len - off))
    return FALSE;
  off += 1;
  if(!FlyCborGetSimple(p + off, len - off, &simple, &consumed) || simple != FLYCBOR_SIMPLE_UNDEFINED)
    return FALSE;
  off += consumed;
  if(!FlyCborGetSimple(p + off, len - off, &simple, &consumed) || simple != 0)
    return FALSE;
  off += consumed;
  if(!FlyCborGetSimple(p + off, len - off, &simple, &consumed) || simple != 32 || consumed != 2)
    return FALSE;
  off += consumed;

  if(!TcCborExpectKey(p, len, "tagged", &off))
    return FALSE;
  if(FlyCborGetType(p + off, len - off) != FLYCBOR_TAG)
    return FALSE;
  if(!FlyCborGetTag(p + off, len - off, &tag, &consumed) || tag != 1 || consumed != 1)
    return FALSE;
  off += consumed;
  if(!FlyCborGetUint(p + off, len - off, &u, &consumed) || u != 1363896240ULL)
    return FALSE;
  off += consumed;

  if(!TcCborExpectKey(p, len, "tagArr", &off))
    return FALSE;
  if(!FlyCborGetTag(p + off, len - off, &tag, &consumed) || tag != 32)
    return FALSE;
  off += consumed;
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != 3)
    return FALSE;
  if(!FlyCborSkip(p + off, len - off, &used))
    return FALSE;
  off += used;

  if(!TcCborExpectKey(p, len, "tagMap", &off))
    return FALSE;
  if(!FlyCborGetTag(p + off, len - off, &tag, &consumed) || tag != 55799)
    return FALSE;
  off += consumed;
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != 1)
    return FALSE;
  if(!FlyCborSkip(p + off, len - off, &used))
    return FALSE;
  off += used;

  if(!TcCborExpectKey(p, len, "inner", &off))
    return FALSE;
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != 1)
    return FALSE;
  off += consumed;
  if(!TcCborExpectKey(p, len, "arr", &off))
    return FALSE;
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != 4)
    return FALSE;
  off += consumed;
  // {"x":1}
  if(FlyCborGetType(p + off, len - off) != FLYCBOR_MAP)
    return FALSE;
  if(!FlyCborSkip(p + off, len - off, &used))
    return FALSE;
  {
    size_t tmp = off + 1;
    if(!TcCborExpectKey(p, len, "x", &tmp))
      return FALSE;
    if(!FlyCborGetUint(p + tmp, len - tmp, &u, &consumed) || u != 1)
      return FALSE;
  }
  off += used;
  // [2,3]
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != 2)
    return FALSE;
  off += consumed;
  if(!FlyCborGetUint(p + off, len - off, &u, &consumed) || u != 2)
    return FALSE;
  off += consumed;
  if(!FlyCborGetUint(p + off, len - off, &u, &consumed) || u != 3)
    return FALSE;
  off += consumed;
  // {} and []
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != 0 ||
     FlyCborGetType(p + off, len - off) != FLYCBOR_MAP)
    return FALSE;
  off += consumed;
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != 0 ||
     FlyCborGetType(p + off, len - off) != FLYCBOR_ARRAY)
    return FALSE;
  off += consumed;

  if(!TcCborExpectKey(p, len, "big", &off))
    return FALSE;
  // 25 items, 2-byte header 0x98 0x19
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != 25 || consumed != 2)
    return FALSE;
  if(p[off] != 0x98 || p[off + 1] != 25)
    return FALSE;
  off += consumed;
  for(i = 0; i < 25; ++i)
  {
    if(!FlyCborGetUint(p + off, len - off, &u, &consumed) || u != i)
      return FALSE;
    off += consumed;
  }

#if FLYCBOR_CFG_FLOAT
  if(!TcCborExpectKey(p, len, "floats", &off))
    return FALSE;
  if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != 4)
    return FALSE;
  off += consumed;
  for(i = 0; i < 4; ++i)
  {
    if(!FlyCborGetFloat(p + off, len - off, &d, &consumed))
      return FALSE;
    if(memcmp(&d, &aExp[i], sizeof(d)) != 0)
      return FALSE;
    off += consumed;
  }
#endif

  if(off != mapOff + mapLen)
    return FALSE;

  // [3] [[{"a":1}], [[{}]], []]
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 3)
    return FALSE;
  off += consumed;
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 1)
    return FALSE;
  off += consumed;
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 1)
    return FALSE;
  off += consumed;
  if(!TcCborExpectKey(p, len, "a", &off))
    return FALSE;
  if(!FlyCborGetUint(p + off, len - off, &u, &consumed) || u != 1)
    return FALSE;
  off += consumed;
  // [[{}]]
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 1)
    return FALSE;
  off += consumed;
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 1)
    return FALSE;
  off += consumed;
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 0 ||
     FlyCborGetType(p + off, len - off) != FLYCBOR_MAP)
    return FALSE;
  off += consumed;
  // []
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 0 ||
     FlyCborGetType(p + off, len - off) != FLYCBOR_ARRAY)
    return FALSE;
  off += consumed;

  // [4] 30 maps, 2-byte header
  if(!FlyCborGetCount(p + off, len - off, &count, &consumed) || count != 30 || consumed != 2)
    return FALSE;
  if(p[off] != 0x98 || p[off + 1] != 30)
    return FALSE;
  off += consumed;
  for(i = 0; i < 30; ++i)
  {
    if(!FlyCborGetCount(p + off, len - off, &count2, &consumed) || count2 != 1)
      return FALSE;
    off += consumed;
    if(!TcCborExpectKey(p, len, "i", &off))
      return FALSE;
    if(!FlyCborGetUint(p + off, len - off, &u, &consumed) || u != i)
      return FALSE;
    off += consumed;
  }

  UNUSED(type);
  return (off == len) ? TRUE : FALSE;
}

/*!------------------------------------------------------------------------------------------------
  Encode and decode a rich document with the public FlyCbor API, then walk it back.

  Covers mixed nesting (arrays in arrays/maps, maps in arrays/maps), empty array and map,
  uint/nint 1-9 byte headers including UINT64_MAX and INT64_MIN, UTF-8 keys and values,
  empty and binary bytes, bool/null/undefined/simple, tags around scalars and containers,
  PutEnd header growth at two nesting levels, size-only then exact-buffer encode, and Skip
  over mixed items. With FLYCBOR_CFG_FLOAT, also floats.
*///-----------------------------------------------------------------------------------------------
void TcCborRichDocument(void)
{
  flyCbor_t   size;
  flyCbor_t   copy;
  uint8_t    *pBuf    = NULL;
  uint8_t    *pCopy   = NULL;
  size_t      len;
  size_t      len2;
  size_t      consumed;
  uint8_t     aTiny[4];

  FlyTestBegin();

  // PutSimple: undefined, simple 32, reject 24-31 (encoder not in error)
  FlyCborInit(&size, aTiny, sizeof(aTiny));
  FlyTestAssert(FlyCborPutSimple(&size, FLYCBOR_SIMPLE_UNDEFINED) == 1 && aTiny[0] == 0xf7);
  FlyCborInit(&size, aTiny, sizeof(aTiny));
  FlyTestAssert(FlyCborPutSimple(&size, 32) == 2 && aTiny[0] == 0xf8 && aTiny[1] == 32);
  FlyCborInit(&size, aTiny, sizeof(aTiny));
  FlyTestAssert(FlyCborPutSimple(&size, 24) == 0);
  FlyTestAssert(FlyCborPutSimple(&size, 31) == 0);
  FlyTestAssert(FlyCborPutSimple(&size, 0) == 1 && aTiny[0] == 0xe0);
  FlyTestAssert(FlyCborLen(&size) == 1);

  // size-only, then exact-size buffer
  FlyCborInit(&size, NULL, 0);
  len = TcCborPutRich(&size);
  FlyTestAssert(len != 0);
  pBuf = FlyAlloc(len);
  FlyTestAssert(pBuf);
  FlyCborInit(&size, pBuf, len);
  len2 = TcCborPutRich(&size);
  FlyTestAssert(len2 == len);
  FlyTestAssert(FlyCborSkip(pBuf, len, &consumed) && consumed == len);

  if(!TcCborCheckRich(pBuf, len))
  {
    FlyTestPrintf("structural walk failed, %zu bytes:\n", len);
    FlyTestDump(pBuf, (unsigned)len);
    FlyTestFailed();
  }

  // one byte too small fails and doesn't overrun; size-only still matches
  {
    uint8_t *pShort = FlyAlloc(len);
    FlyTestAssert(pShort);
    memcpy(pShort, pBuf, len);
    memset(pShort, 0xa5, len);
    FlyCborInit(&size, pShort, len - 1);
    FlyTestAssert(TcCborPutRich(&size) == 0);
    FlyTestAssert(pShort[len - 1] == 0xa5);
    FlyFree(pShort);
  }

  // decode walk, re-encode with the public API, exact bytes
  pCopy = FlyAlloc(len);
  FlyTestAssert(pCopy);
  FlyCborInit(&copy, pCopy, len);
  FlyTestAssert(TcCborCopy(&copy, pBuf, len, &consumed) && consumed == len);
  FlyTestAssert(FlyCborLen(&copy) == len);
  if(!TcCborCmp(pCopy, FlyCborLen(&copy), pBuf, len))
    FlyTestFailed();
  FlyTestAssert(TcCborCheckRich(pCopy, len));

  if(FlyTestVerbose())
    FlyTestPrintf("\nrich document %zu bytes\n", len);

  FlyTestEnd();
  if(pBuf)
    FlyFree(pBuf);
  if(pCopy)
    FlyFree(pCopy);
}


/*!------------------------------------------------------------------------------------------------
  JSON -> CBOR -> JSON with FlyJson and FlyCbor, built-in fixture
*///-----------------------------------------------------------------------------------------------
void TcCborJsonRoundTrip(void)
{
  // {"a":1,"b":[true,null],"c":"\u6df1\u3044","d":-1000}
  static const char szSmall[] = "{\"a\":1,\"b\":[true,null],\"c\":\"\xe6\xb7\xb1\xe3\x81\x84\",\"d\":-1000}";
  static const uint8_t aSmall[] = { 0xa4, 0x61, 0x61, 0x01, 0x61, 0x62, 0x82, 0xf5, 0xf6, 0x61, 0x63,
                                    0x66, 0xe6, 0xb7, 0xb1, 0xe3, 0x81, 0x84, 0x61, 0x64, 0x39, 0x03, 0xe7 };
  uint8_t    *pCbor = NULL;
  size_t      cborLen;
  char       *szOut = NULL;

  FlyTestBegin();

  // small, exact bytes
  FlyTestAssert(TcJsonRoundTrip(szSmall, &pCbor, &cborLen, &szOut));
  FlyTestAssert(TcCborCmp(pCbor, cborLen, aSmall, sizeof(aSmall)));
  FlyTestAssert(strcmp(szOut, szSmall) == 0);
  FlyFree(pCbor);
  FlyFree(szOut);
  pCbor = NULL;
  szOut = NULL;

  // array-in-array JSON (the former FlyJsonPutBegin bug) with exact CBOR bytes
  {
    static const char szArrArr[] = "[[1,2],[3],{\"a\":[[1],[2]]}]";
    static const uint8_t aArrArr[] = {
      0x83, 0x82, 0x01, 0x02, 0x81, 0x03, 0xa1, 0x61, 0x61, 0x82, 0x81, 0x01, 0x81, 0x02
    };
    FlyFree(pCbor);
    FlyFree(szOut);
    pCbor = NULL;
    szOut = NULL;
    FlyTestAssert(TcJsonRoundTrip(szArrArr, &pCbor, &cborLen, &szOut));
    FlyTestAssert(TcCborCmp(pCbor, cborLen, aArrArr, sizeof(aArrArr)));
    FlyTestAssert(strcmp(szOut, szArrArr) == 0);
    FlyFree(pCbor);
    FlyFree(szOut);
    pCbor = NULL;
    szOut = NULL;
  }

  // fixture: compact JSON comes back byte for byte
  FlyTestAssert(FlyJsonIsJson(m_szJsonFixture));
  FlyTestAssert(TcJsonRoundTrip(m_szJsonFixture, &pCbor, &cborLen, &szOut));
  if(strcmp(szOut, m_szJsonFixture) != 0)
  {
    FlyTestPrintf("\nin:  %s\nout: %s\n", m_szJsonFixture, szOut);
    FlyTestFailed();
  }
  if(FlyTestVerbose())
  {
    FlyTestPrintf("\nJSON %zu bytes, CBOR %zu bytes\n", strlen(m_szJsonFixture), cborLen);
    FlyTestDump(pCbor, (unsigned)cborLen);
  }
  FlyTestAssert(cborLen < strlen(m_szJsonFixture));

  // top-level array
  FlyFree(pCbor);
  FlyFree(szOut);
  pCbor = NULL;
  szOut = NULL;
  FlyTestAssert(TcJsonRoundTrip("[1,{\"a\":[]},\"x\",null,-5]", &pCbor, &cborLen, &szOut));
  FlyTestAssert(strcmp(szOut, "[1,{\"a\":[]},\"x\",null,-5]") == 0);

  // pretty JSON input comes back structurally equal (whitespace dropped)
  FlyFree(pCbor);
  FlyFree(szOut);
  pCbor = NULL;
  szOut = NULL;
  FlyTestAssert(TcJsonRoundTrip("{\n  \"one\" : 1,\n  \"arr\" : [ true , false ]\n}\n", NULL, NULL, &szOut));
  FlyTestAssert(strcmp(szOut, "{\"one\":1,\"arr\":[true,false]}") == 0);

  FlyTestEnd();
  if(pCbor)
    FlyFree(pCbor);
  if(szOut)
    FlyFree(szOut);
}

/*!------------------------------------------------------------------------------------------------
  JSON -> CBOR -> JSON for any .json files given on the command line. Passes if none given.
*///-----------------------------------------------------------------------------------------------
void TcCborJsonFiles(void)
{
  char       *szJson = NULL;
  uint8_t    *pCbor  = NULL;
  size_t      cborLen;
  unsigned    i;

  FlyTestBegin();

  if(m_numJsonFiles == 0)
    FlyTestPrintf("(no .json files on command line) ");

  for(i = 0; i < m_numJsonFiles; ++i)
  {
    FlyTestPrintf("\n  %s: ", m_aszJsonFiles[i]);
    szJson = FlyFileRead(m_aszJsonFiles[i]);
    if(!szJson)
    {
      FlyTestPrintf("cannot read file\n");
      FlyTestFailed();
    }
    if(!TcJsonRoundTrip(szJson, &pCbor, &cborLen, NULL))
      FlyTestFailed();
    FlyTestPrintf("JSON %zu bytes, CBOR %zu bytes, round trip OK\n", strlen(szJson), cborLen);
    FlyFree(pCbor);
    pCbor = NULL;
    FlyFree(szJson);
    szJson = NULL;
  }

  FlyTestEnd();
  if(szJson)
    FlyFree(szJson);
  if(pCbor)
    FlyFree(pCbor);
}

/*-------------------------------------------------------------------------------------------------
  Test each function
*///-----------------------------------------------------------------------------------------------
int main(int argc, const char *argv[])
{
  const char          szName[] = "test_cbor";
  const sTestCase_t   aTestCases[] =
  {
    { "TcCborRfcScalars",     TcCborRfcScalars },
    { "TcCborRfcContainers",  TcCborRfcContainers },
    { "TcCborHeaders",        TcCborHeaders },
    { "TcCborNestedGrow",     TcCborNestedGrow },
    { "TcCborDecodeEdges",    TcCborDecodeEdges },
    { "TcCborTruncated",      TcCborTruncated },
    { "TcCborOverflow",       TcCborOverflow },
    { "TcCborMapOdd",         TcCborMapOdd },
    { "TcCborHandles",        TcCborHandles },
    { "TcCborSizeOnly",       TcCborSizeOnly },
    { "TcCborUtf8",           TcCborUtf8 },
    { "TcCborTag",            TcCborTag },
    { "TcCborDepth",          TcCborDepth },
    { "TcCborRichDocument",   TcCborRichDocument },
#if FLYCBOR_CFG_FLOAT
    { "TcCborFloat",          TcCborFloat },
#endif
    { "TcCborJsonRoundTrip",  TcCborJsonRoundTrip },
    { "TcCborJsonFiles",      TcCborJsonFiles },
  };
  hTestSuite_t        hSuite;
  int                 ret;
  int                 i;
  size_t              len;

  // any argument ending in .json is a file to round trip (see TcCborJsonFiles)
  for(i = 1; i < argc && m_numJsonFiles < TC_MAX_JSON_FILES; ++i)
  {
    len = strlen(argv[i]);
    if(len > 5 && strcmp(&argv[i][len - 5], ".json") == 0)
      m_aszJsonFiles[m_numJsonFiles++] = argv[i];
  }

  FlyTestInit(szName, argc, argv);
  hSuite = FlyTestNew(szName, NumElements(aTestCases), aTestCases);
  FlyTestRun(hSuite);
  ret = FlyTestSummary(hSuite);
  FlyTestFree(hSuite);

  return ret;
}
