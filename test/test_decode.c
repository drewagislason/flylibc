/*!************************************************************************************************
  @file test_decode.c

  @brief  Unit tests for FlyDecode module
  @copyright 2026 Drew Gislason
  @ingroup test
*///***********************************************************************************************
#include "FlyTest.h"
#include "FlyDecode.h"

/*!------------------------------------------------------------------------------------------------
  Test 8/16/32/64-bit signed and unsigned big-endian (default) and little-endian (Le) encoding.
*///-----------------------------------------------------------------------------------------------
void TcDecodeFixedInts(void)
{
  uint8_t         buf[16];
  uint8_t        *pOut;
  const uint8_t  *pIn;

  FlyTestBegin();

  // 8-bit signed & unsigned
  {
    int8_t  i8 = 0;
    uint8_t u8 = 0;
    pOut = FlyEncodeInt8(buf, sizeof(buf), -42);
    if((pOut != buf + 1) || (buf[0] != 0xD6U))
      FlyTestFailed();
    pIn = FlyDecodeInt8(&i8, buf, 1);
    if((pIn != buf + 1) || (i8 != -42))
      FlyTestFailed();

    pOut = FlyEncodeUint8(buf, sizeof(buf), 0xABU);
    if((pOut != buf + 1) || (buf[0] != 0xABU))
      FlyTestFailed();
    pIn = FlyDecodeUint8(&u8, buf, 1);
    if((pIn != buf + 1) || (u8 != 0xABU))
      FlyTestFailed();
  }

  // 16-bit BE and LE
  {
    uint16_t u16 = 0;
    int16_t  i16 = 0;
    pOut = FlyEncodeUint16(buf, sizeof(buf), 0x1234U);
    if((pOut != buf + 2) || (buf[0] != 0x12) || (buf[1] != 0x34))
      FlyTestFailed();
    pIn = FlyDecodeUint16(&u16, buf, 2);
    if((pIn != buf + 2) || (u16 != 0x1234U))
      FlyTestFailed();

    pOut = FlyEncodeUint16Le(buf, sizeof(buf), 0x1234U);
    if((pOut != buf + 2) || (buf[0] != 0x34) || (buf[1] != 0x12))
      FlyTestFailed();
    pIn = FlyDecodeUint16Le(&u16, buf, 2);
    if((pIn != buf + 2) || (u16 != 0x1234U))
      FlyTestFailed();

    pOut = FlyEncodeInt16(buf, sizeof(buf), INT16_MIN);
    if(pOut != buf + 2)
      FlyTestFailed();
    pIn = FlyDecodeInt16(&i16, buf, 2);
    if((pIn != buf + 2) || (i16 != INT16_MIN))
      FlyTestFailed();

    pOut = FlyEncodeInt16Le(buf, sizeof(buf), -12345);
    if(pOut != buf + 2)
      FlyTestFailed();
    pIn = FlyDecodeInt16Le(&i16, buf, 2);
    if((pIn != buf + 2) || (i16 != -12345))
      FlyTestFailed();
  }

  // 32-bit BE and LE
  {
    uint32_t u32 = 0;
    int32_t  i32 = 0;
    pOut = FlyEncodeUint32(buf, sizeof(buf), 0x12345678UL);
    if((pOut != buf + 4) || (buf[0] != 0x12) || (buf[1] != 0x34) || (buf[2] != 0x56) || (buf[3] != 0x78))
      FlyTestFailed();
    pIn = FlyDecodeUint32(&u32, buf, 4);
    if((pIn != buf + 4) || (u32 != 0x12345678UL))
      FlyTestFailed();

    pOut = FlyEncodeUint32Le(buf, sizeof(buf), 0x12345678UL);
    if((pOut != buf + 4) || (buf[0] != 0x78) || (buf[1] != 0x56) || (buf[2] != 0x34) || (buf[3] != 0x12))
      FlyTestFailed();
    pIn = FlyDecodeUint32Le(&u32, buf, 4);
    if((pIn != buf + 4) || (u32 != 0x12345678UL))
      FlyTestFailed();

    pOut = FlyEncodeInt32(buf, sizeof(buf), INT32_MIN);
    if(pOut != buf + 4)
      FlyTestFailed();
    pIn = FlyDecodeInt32(&i32, buf, 4);
    if((pIn != buf + 4) || (i32 != INT32_MIN))
      FlyTestFailed();

    pOut = FlyEncodeInt32Le(buf, sizeof(buf), -987654321);
    if(pOut != buf + 4)
      FlyTestFailed();
    pIn = FlyDecodeInt32Le(&i32, buf, 4);
    if((pIn != buf + 4) || (i32 != -987654321))
      FlyTestFailed();
  }

  // 64-bit BE and LE
  {
    uint64_t u64 = 0;
    int64_t  i64 = 0;
    const uint64_t val = 0x0123456789ABCDEFULL;
    pOut = FlyEncodeUint64(buf, sizeof(buf), val);
    if((pOut != buf + 8) || (buf[0] != 0x01) || (buf[7] != 0xEF))
      FlyTestFailed();
    pIn = FlyDecodeUint64(&u64, buf, 8);
    if((pIn != buf + 8) || (u64 != val))
      FlyTestFailed();

    pOut = FlyEncodeUint64Le(buf, sizeof(buf), val);
    if((pOut != buf + 8) || (buf[0] != 0xEF) || (buf[7] != 0x01))
      FlyTestFailed();
    pIn = FlyDecodeUint64Le(&u64, buf, 8);
    if((pIn != buf + 8) || (u64 != val))
      FlyTestFailed();

    pOut = FlyEncodeInt64(buf, sizeof(buf), INT64_MIN);
    if(pOut != buf + 8)
      FlyTestFailed();
    pIn = FlyDecodeInt64(&i64, buf, 8);
    if((pIn != buf + 8) || (i64 != INT64_MIN))
      FlyTestFailed();

    pOut = FlyEncodeInt64Le(buf, sizeof(buf), INT64_MAX);
    if(pOut != buf + 8)
      FlyTestFailed();
    pIn = FlyDecodeInt64Le(&i64, buf, 8);
    if((pIn != buf + 8) || (i64 != INT64_MAX))
      FlyTestFailed();
  }

  // Bounds & NULL checks
  {
    uint64_t u64 = 0;
    if(FlyEncodeUint16(NULL, 2, 1) != NULL)
      FlyTestFailed();
    if(FlyEncodeUint16(buf, 1, 1) != NULL)
      FlyTestFailed();
    if(FlyEncodeUint32(buf, 3, 1) != NULL)
      FlyTestFailed();
    if(FlyEncodeUint64(buf, 7, 1) != NULL)
      FlyTestFailed();
    if(FlyDecodeUint64(&u64, buf, 7) != NULL)
      FlyTestFailed();
    if(FlyDecodeUint64(NULL, buf, 8) != NULL)
      FlyTestFailed();
    if(FlyDecodeUint64(&u64, NULL, 8) != NULL)
      FlyTestFailed();
  }

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Test variable byte-length (1..8 bytes) BE and LE unsigned and signed integers.
*///-----------------------------------------------------------------------------------------------
void TcDecodeVarBytes(void)
{
  uint8_t         buf[16];
  uint8_t        *pOut;
  const uint8_t  *pIn;
  unsigned        n;

  FlyTestBegin();

  // 1..8 byte unsigned BE & LE round trips
  for(n = 1; n <= 8; ++n)
  {
    uint64_t maxVal = (n == 8) ? UINT64_MAX : (((uint64_t)1 << (n * 8)) - 1);
    uint64_t testVal = maxVal & 0x0102030405060708ULL;
    uint64_t got = 0;

    pOut = FlyEncodeUintN(buf, sizeof(buf), testVal, n);
    if(pOut != buf + n)
      FlyTestFailed();
    pIn = FlyDecodeUintN(&got, buf, n, n);
    if((pIn != buf + n) || (got != testVal))
      FlyTestFailed();

    pOut = FlyEncodeUintNLe(buf, sizeof(buf), maxVal, n);
    if(pOut != buf + n)
      FlyTestFailed();
    pIn = FlyDecodeUintNLe(&got, buf, n, n);
    if((pIn != buf + n) || (got != maxVal))
      FlyTestFailed();

    // Overflow rejection when n < 8
    if(n < 8)
    {
      if(FlyEncodeUintN(buf, sizeof(buf), maxVal + 1, n) != NULL)
        FlyTestFailed();
      if(FlyEncodeUintNLe(buf, sizeof(buf), maxVal + 1, n) != NULL)
        FlyTestFailed();
    }
  }

  // 3-byte signed negative & positive BE & LE (sign extension)
  {
    int64_t got = 0;
    pOut = FlyEncodeIntN(buf, sizeof(buf), -1, 3);
    if((pOut != buf + 3) || (buf[0] != 0xFF) || (buf[1] != 0xFF) || (buf[2] != 0xFF))
      FlyTestFailed();
    pIn = FlyDecodeIntN(&got, buf, 3, 3);
    if((pIn != buf + 3) || (got != -1))
      FlyTestFailed();

    pOut = FlyEncodeIntN(buf, sizeof(buf), -8388608LL, 3);
    if(pOut != buf + 3)
      FlyTestFailed();
    pIn = FlyDecodeIntN(&got, buf, 3, 3);
    if((pIn != buf + 3) || (got != -8388608LL))
      FlyTestFailed();

    // Out of range for 3-byte signed
    if(FlyEncodeIntN(buf, sizeof(buf), 8388608LL, 3) != NULL)
      FlyTestFailed();
    if(FlyEncodeIntN(buf, sizeof(buf), -8388609LL, 3) != NULL)
      FlyTestFailed();

    // LE signed 5-byte negative
    pOut = FlyEncodeIntNLe(buf, sizeof(buf), -0x123456789LL, 5);
    if(pOut != buf + 5)
      FlyTestFailed();
    pIn = FlyDecodeIntNLe(&got, buf, 5, 5);
    if((pIn != buf + 5) || (got != -0x123456789LL))
      FlyTestFailed();
  }

  // Invalid nBytes (0 and 9)
  {
    uint64_t u = 0;
    if(FlyEncodeUintN(buf, sizeof(buf), 1, 0) != NULL)
      FlyTestFailed();
    if(FlyEncodeUintN(buf, sizeof(buf), 1, 9) != NULL)
      FlyTestFailed();
    if(FlyDecodeUintN(&u, buf, sizeof(buf), 0) != NULL)
      FlyTestFailed();
    if(FlyDecodeUintN(&u, buf, sizeof(buf), 9) != NULL)
      FlyTestFailed();
  }

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Test unsigned LEB128 and signed ZigZag+LEB128 varints (Protobuf compatible).
*///-----------------------------------------------------------------------------------------------
void TcDecodeVarints(void)
{
  uint8_t         buf[16];
  uint8_t        *pOut;
  const uint8_t  *pIn;
  unsigned        i;

  static const uint64_t aUvals[] =
  {
    0ULL, 1ULL, 127ULL, 128ULL, 300ULL, 16383ULL, 16384ULL,
    0xFFFFFFFFULL, 0x100000000ULL, (1ULL << 63) - 1, (1ULL << 63), UINT64_MAX
  };

  static const int64_t aSvals[] =
  {
    0LL, -1LL, 1LL, -2LL, 2LL, -64LL, 63LL, -65LL, 64LL,
    -1000000LL, 1000000LL, INT32_MIN, INT32_MAX, INT64_MIN, INT64_MAX
  };

  FlyTestBegin();

  // Protobuf textbook vector: 300 -> AC 02
  pOut = FlyEncodeVarUint(buf, sizeof(buf), 300ULL);
  if((pOut != buf + 2) || (buf[0] != 0xACU) || (buf[1] != 0x02U))
    FlyTestFailed();

  // ZigZag textbook vectors: 0->00, -1->01, 1->02, -2->03, 2->04
  {
    int64_t  vals[5] = { 0, -1, 1, -2, 2 };
    uint8_t  exp[5]  = { 0x00, 0x01, 0x02, 0x03, 0x04 };
    for(i = 0; i < 5; ++i)
    {
      pOut = FlyEncodeVarInt(buf, sizeof(buf), vals[i]);
      if((pOut != buf + 1) || (buf[0] != exp[i]))
        FlyTestFailed();
    }
  }

  for(i = 0; i < NumElements(aUvals); ++i)
  {
    uint64_t got = 0;
    size_t   expLen = FlyEncodeVarUintLen(aUvals[i]);
    pOut = FlyEncodeVarUint(buf, sizeof(buf), aUvals[i]);
    if((pOut == NULL) || ((size_t)(pOut - buf) != expLen))
      FlyTestFailed();
    // Exact buffer too small by 1 must fail
    if(FlyEncodeVarUint(buf, expLen - 1, aUvals[i]) != NULL)
      FlyTestFailed();
    pIn = FlyDecodeVarUint(&got, buf, expLen);
    if((pIn != buf + expLen) || (got != aUvals[i]))
      FlyTestFailed();
  }

  for(i = 0; i < NumElements(aSvals); ++i)
  {
    int64_t got = 0;
    size_t  expLen = FlyEncodeVarIntLen(aSvals[i]);
    pOut = FlyEncodeVarInt(buf, sizeof(buf), aSvals[i]);
    if((pOut == NULL) || ((size_t)(pOut - buf) != expLen))
      FlyTestFailed();
    pIn = FlyDecodeVarInt(&got, buf, expLen);
    if((pIn != buf + expLen) || (got != aSvals[i]))
      FlyTestFailed();
  }

  // Truncated varint & overflowing 10th byte (> 0x01) must fail
  {
    static const uint8_t aTrunc[]    = { 0x80, 0x80 };
    static const uint8_t aOverflow[] = { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x02 };
    static const uint8_t aTooLong[]  = { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x01 };
    uint64_t got = 0;

    if(FlyDecodeVarUint(&got, aTrunc, sizeof(aTrunc)) != NULL)
      FlyTestFailed();
    if(FlyDecodeVarUint(&got, aOverflow, sizeof(aOverflow)) != NULL)
      FlyTestFailed();
    if(FlyDecodeVarUint(&got, aTooLong, sizeof(aTooLong)) != NULL)
      FlyTestFailed();
  }

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Test IEEE 754 float and double BE & LE round trips.
*///-----------------------------------------------------------------------------------------------
#ifdef FLY_FLOAT
void TcDecodeFloatDouble(void)
{
  uint8_t         buf[16];
  uint8_t        *pOut;
  const uint8_t  *pIn;
  float           f = 0.0f;
  double          d = 0.0;

  FlyTestBegin();

  // 1.0f = 0x3F800000
  pOut = FlyEncodeFloat(buf, sizeof(buf), 1.0f);
  if((pOut != buf + 4) || (buf[0] != 0x3F) || (buf[1] != 0x80) || (buf[2] != 0x00) || (buf[3] != 0x00))
    FlyTestFailed();
  pIn = FlyDecodeFloat(&f, buf, 4);
  if((pIn != buf + 4) || (f != 1.0f))
    FlyTestFailed();

  pOut = FlyEncodeFloatLe(buf, sizeof(buf), -3.5f);
  if(pOut != buf + 4)
    FlyTestFailed();
  pIn = FlyDecodeFloatLe(&f, buf, 4);
  if((pIn != buf + 4) || (f != -3.5f))
    FlyTestFailed();

  // -2.0 = 0xC000000000000000
  pOut = FlyEncodeDouble(buf, sizeof(buf), -2.0);
  if((pOut != buf + 8) || (buf[0] != 0xC0) || (buf[7] != 0x00))
    FlyTestFailed();
  pIn = FlyDecodeDouble(&d, buf, 8);
  if((pIn != buf + 8) || (d != -2.0))
    FlyTestFailed();

  pOut = FlyEncodeDoubleLe(buf, sizeof(buf), 3.141592653589793);
  if(pOut != buf + 8)
    FlyTestFailed();
  pIn = FlyDecodeDoubleLe(&d, buf, 8);
  if((pIn != buf + 8) || (d != 3.141592653589793))
    FlyTestFailed();

  FlyTestEnd();
}
#endif

int main(int argc, const char *argv[])
{
  const char        szName[] = "test_decode";
  const sTestCase_t aTestCases[] =
  {
    { "TcDecodeFixedInts",   TcDecodeFixedInts, NULL },
    { "TcDecodeVarBytes",    TcDecodeVarBytes, NULL },
    { "TcDecodeVarints",     TcDecodeVarints, NULL },
#ifdef FLY_FLOAT
    { "TcDecodeFloatDouble", TcDecodeFloatDouble, NULL }
#endif
  };
  hTestSuite_t      hSuite;
  int               ret;

  FlyTestInit(szName, argc, argv);
  hSuite = FlyTestNew(szName, NumElements(aTestCases), aTestCases);
  FlyTestRun(hSuite);
  ret = FlyTestSummary(hSuite);
  FlyTestFree(hSuite);

  return ret;
}
