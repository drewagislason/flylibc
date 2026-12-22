/*!************************************************************************************************
  @file test_bundle.c

  @brief  Unit tests for FlyBundle (RFC 9171 BPv7) module
  @copyright 2026 Drew Gislason
  @ingroup test
*///***********************************************************************************************
#include "FlyTest.h"
#include "FlyBundle.h"

/*!------------------------------------------------------------------------------------------------
  Test CRC-16 X.25 and CRC-32C Castagnoli against known RFC 7143 / RFC 9171 test vectors.
*///-----------------------------------------------------------------------------------------------
void TcBundleCrc(void)
{
  static const uint8_t  a123456789[] = "123456789";
  uint8_t               aBuf[32];
  unsigned              i;

  FlyTestBegin();

  // CRC-16 X.25("123456789") = 0x906E
  if(FlyBundleCrc16(a123456789, 9) != 0x906EU)
    FlyTestFailed();

  // CRC-32C("123456789") = 0xE3069283
  if(FlyBundleCrc32c(a123456789, 9) != 0xE3069283UL)
    FlyTestFailed();

  // RFC 7143 Appendix A.4 vectors
  memset(aBuf, 0x00, sizeof(aBuf));
  if(FlyBundleCrc32c(aBuf, sizeof(aBuf)) != 0x8A9136AAUL)
    FlyTestFailed();

  memset(aBuf, 0xFF, sizeof(aBuf));
  if(FlyBundleCrc32c(aBuf, sizeof(aBuf)) != 0x62A8AB43UL)
    FlyTestFailed();

  for(i = 0; i < sizeof(aBuf); ++i)
    aBuf[i] = (uint8_t)i;
  if(FlyBundleCrc32c(aBuf, sizeof(aBuf)) != 0x46DD794EUL)
    FlyTestFailed();

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Test exact byte-for-byte encoding and decoding of the example bundle in FlyBundle.c:
  ipn:1.1 -> ipn:2.1, report-to ipn:1.0, timestamp [850948695935, 0], lifetime 86400000,
  primary CRC-16 = 0xbdc9, payload = "Hello World" (no CRC).
*///-----------------------------------------------------------------------------------------------
void TcBundleExampleWire(void)
{
  static const uint8_t aExpected[] =
  {
    0x9f,
      0x89,
        0x07,
        0x00,
        0x01,
        0x82, 0x02, 0x82, 0x02, 0x01,
        0x82, 0x02, 0x82, 0x01, 0x01,
        0x82, 0x02, 0x82, 0x01, 0x00,
        0x82, 0x1b, 0x00, 0x00, 0x00, 0xc6, 0x20, 0x7e, 0xa7, 0x7f, 0x00,
        0x1a, 0x05, 0x26, 0x5c, 0x00,
        0x42, 0xbd, 0xc9,
      0x85,
        0x01,
        0x01,
        0x00,
        0x00,
        0x4b, 'H', 'e', 'l', 'l', 'o', ' ', 'W', 'o', 'r', 'l', 'd',
    0xff
  };
  static const char szPayload[] = "Hello World";
  flyBundle_t       b;
  flyBundle_t       dec;
  uint8_t           wire[128];
  size_t            outLen = 0;
  size_t            consumed = 0;
  bundleErr_t       err;

  FlyTestBegin();

  FlyBundleInit(&b);
  b.crcType           = BUNDLE_CRC_16;
  FlyBundleEidSetIpn(&b.dst, 2, 1);
  FlyBundleEidSetIpn(&b.src, 1, 1);
  FlyBundleEidSetIpn(&b.reportTo, 1, 0);
  b.timestamp.dtnTime = 850948695935LL;
  b.timestamp.seqNum  = 0;
  b.lifetime          = 86400000ULL;
  b.pPayload          = (const uint8_t *)szPayload;
  b.payloadLen        = 11;

  err = FlyBundleEncode(wire, sizeof(wire), &outLen, &b);
  if((err != BUNDLE_ERR_NONE) || (outLen != sizeof(aExpected)))
  {
    FlyLogPrintf("Encode err=%s outLen=%zu expected=%zu\n",
      FlyBundleErrStr(err), outLen, sizeof(aExpected));
    FlyTestFailed();
  }
  if(memcmp(wire, aExpected, sizeof(aExpected)) != 0)
  {
    FlyLogPrintf("Wire bytes did not match FlyBundle.c example!\n");
    FlyTestFailed();
  }

  err = FlyBundleDecode(&dec, wire, outLen, &consumed);
  if((err != BUNDLE_ERR_NONE) || (consumed != outLen))
    FlyTestFailed();

  if((dec.version != 7) || (dec.flags != 0) || (dec.crcType != BUNDLE_CRC_16))
    FlyTestFailed();
  if((dec.dst.scheme != BUNDLE_SCHEME_IPN) || (dec.dst.node != 2) || (dec.dst.service != 1))
    FlyTestFailed();
  if((dec.src.scheme != BUNDLE_SCHEME_IPN) || (dec.src.node != 1) || (dec.src.service != 1))
    FlyTestFailed();
  if((dec.reportTo.scheme != BUNDLE_SCHEME_IPN) || (dec.reportTo.node != 1) || (dec.reportTo.service != 0))
    FlyTestFailed();
  if((dec.timestamp.dtnTime != 850948695935LL) || (dec.timestamp.seqNum != 0))
    FlyTestFailed();
  if(dec.lifetime != 86400000ULL)
    FlyTestFailed();
  if((dec.payloadLen != 11) || (memcmp(dec.pPayload, "Hello World", 11) != 0))
    FlyTestFailed();

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Test CRC-32C, dtn: and dtn:none EIDs, fragmented bundles, standard extension blocks
  (Previous Node, Bundle Age, Hop Count), and custom extension blocks.
*///-----------------------------------------------------------------------------------------------
void TcBundleFullFeatures(void)
{
  static const uint8_t  aPayload[] = { 0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0x02 };
  static const uint8_t  aCustom[]  = { 0xCA, 0xFE, 0xBA, 0xBE };
  flyBundle_t           b;
  flyBundle_t           dec;
  uint8_t               wire[512];
  size_t                outLen = 0;
  size_t                consumed = 0;
  bundleErr_t           err;

  FlyTestBegin();

  // 1. Fragmented bundle with dtn:// EIDs, CRC-32C, Previous Node, Bundle Age, Hop Count, custom ext
  FlyBundleInit(&b);
  b.flags             = BUNDLE_FLAG_IS_FRAGMENT | BUNDLE_FLAG_APP_ACK_REQ;
  b.crcType           = BUNDLE_CRC_32C;
  if(!FlyBundleEidSetDtn(&b.dst, "//mars-relay/telemetry"))
    FlyTestFailed();
  if(!FlyBundleEidSetDtn(&b.src, "//earth-ground/cmd"))
    FlyTestFailed();
  FlyBundleEidSetNone(&b.reportTo);
  b.timestamp.dtnTime = 0;  // unknown creation time -> valid because Bundle Age is present
  b.timestamp.seqNum  = 42;
  b.lifetime          = 3600000ULL;
  b.fragOffset        = 1024;
  b.totalAppDataLen   = 4096;

  b.fHasPrevNode      = TRUE;
  FlyBundleEidSetIpn(&b.prevNode, 100, 0);
  b.prevNodeCrcType   = BUNDLE_CRC_16;
  b.prevNodeFlags     = BUNDLE_BLK_FLAG_REPLICATE;

  b.fHasBundleAge     = TRUE;
  b.bundleAge         = 123456ULL;
  b.bundleAgeCrcType  = BUNDLE_CRC_32C;

  b.fHasHopCount      = TRUE;
  b.hopLimit          = 15;
  b.hopCount          = 3;
  b.hopCountCrcType   = BUNDLE_CRC_16;

  b.nExtBlocks            = 1;
  b.aExtBlocks[0].type    = 192;  // experimental/private range
  b.aExtBlocks[0].number  = 7;
  b.aExtBlocks[0].flags   = BUNDLE_BLK_FLAG_DISCARD_BLOCK;
  b.aExtBlocks[0].crcType = BUNDLE_CRC_32C;
  b.aExtBlocks[0].pData   = aCustom;
  b.aExtBlocks[0].dataLen = sizeof(aCustom);

  b.payloadFlags      = BUNDLE_BLK_FLAG_REPORT_ERR;
  b.payloadCrcType    = BUNDLE_CRC_32C;
  b.pPayload          = aPayload;
  b.payloadLen        = sizeof(aPayload);

  err = FlyBundleEncode(wire, sizeof(wire), &outLen, &b);
  if(err != BUNDLE_ERR_NONE)
  {
    FlyLogPrintf("Full encode failed: %s\n", FlyBundleErrStr(err));
    FlyTestFailed();
  }

  err = FlyBundleDecode(&dec, wire, outLen, &consumed);
  if((err != BUNDLE_ERR_NONE) || (consumed != outLen))
  {
    FlyLogPrintf("Full decode failed: %s\n", FlyBundleErrStr(err));
    FlyTestFailed();
  }

  if((dec.flags != b.flags) || (dec.crcType != BUNDLE_CRC_32C))
    FlyTestFailed();
  if((dec.dst.scheme != BUNDLE_SCHEME_DTN) || (strcmp(dec.dst.szSsp, "//mars-relay/telemetry") != 0))
    FlyTestFailed();
  if((dec.src.scheme != BUNDLE_SCHEME_DTN) || (strcmp(dec.src.szSsp, "//earth-ground/cmd") != 0))
    FlyTestFailed();
  if(!FlyBundleEidIsNone(&dec.reportTo))
    FlyTestFailed();
  if((dec.timestamp.dtnTime != 0) || (dec.timestamp.seqNum != 42))
    FlyTestFailed();
  if((dec.fragOffset != 1024) || (dec.totalAppDataLen != 4096))
    FlyTestFailed();
  if(!dec.fHasPrevNode || (dec.prevNode.node != 100) || (dec.prevNode.service != 0))
    FlyTestFailed();
  if(!dec.fHasBundleAge || (dec.bundleAge != 123456ULL))
    FlyTestFailed();
  if(!dec.fHasHopCount || (dec.hopLimit != 15) || (dec.hopCount != 3))
    FlyTestFailed();
  if((dec.nExtBlocks != 1) || (dec.aExtBlocks[0].type != 192) || (dec.aExtBlocks[0].number != 7) ||
     (dec.aExtBlocks[0].dataLen != sizeof(aCustom)) ||
     (memcmp(dec.aExtBlocks[0].pData, aCustom, sizeof(aCustom)) != 0))
    FlyTestFailed();
  if((dec.payloadCrcType != BUNDLE_CRC_32C) || (dec.payloadLen != sizeof(aPayload)) ||
     (memcmp(dec.pPayload, aPayload, sizeof(aPayload)) != 0))
    FlyTestFailed();

  // 2. Anonymous bundle (src == dtn:none) with DO_NOT_FRAGMENT and empty payload
  FlyBundleInit(&b);
  b.flags             = BUNDLE_FLAG_DO_NOT_FRAGMENT;
  FlyBundleEidSetIpn(&b.dst, 5, 1);
  FlyBundleEidSetNone(&b.src);
  FlyBundleEidSetNone(&b.reportTo);
  b.timestamp.dtnTime = 1000;
  b.pPayload          = NULL;
  b.payloadLen        = 0;

  err = FlyBundleEncode(wire, sizeof(wire), &outLen, &b);
  if(err != BUNDLE_ERR_NONE)
    FlyTestFailed();
  err = FlyBundleDecode(&dec, wire, outLen, &consumed);
  if((err != BUNDLE_ERR_NONE) || (dec.payloadLen != 0) || !FlyBundleEidIsNone(&dec.src))
    FlyTestFailed();

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Test error handling: bad CRC, truncated input, bad version, buffer too small, invalid flags,
  missing Bundle Age when creation time is 0, missing payload block.
*///-----------------------------------------------------------------------------------------------
void TcBundleErrors(void)
{
  flyBundle_t b;
  flyBundle_t dec;
  uint8_t     wire[256];
  size_t      outLen = 0;
  size_t      i;

  FlyTestBegin();

  // Build a valid baseline bundle
  FlyBundleInit(&b);
  FlyBundleEidSetIpn(&b.dst, 2, 1);
  FlyBundleEidSetIpn(&b.src, 1, 1);
  FlyBundleEidSetIpn(&b.reportTo, 1, 0);
  b.timestamp.dtnTime = 850948695935LL;
  b.payloadCrcType    = BUNDLE_CRC_16;
  b.pPayload          = (const uint8_t *)"test";
  b.payloadLen        = 4;

  if(FlyBundleEncode(wire, sizeof(wire), &outLen, &b) != BUNDLE_ERR_NONE)
    FlyTestFailed();

  // Every truncated prefix must fail to decode cleanly
  for(i = 0; i < outLen; ++i)
  {
    if(FlyBundleDecode(&dec, wire, i, NULL) == BUNDLE_ERR_NONE)
      FlyTestFailed();
  }

  // Flip a bit in the primary block -> must return BUNDLE_ERR_BAD_CRC
  wire[25] ^= 0x01;
  if(FlyBundleDecode(&dec, wire, outLen, NULL) != BUNDLE_ERR_BAD_CRC)
    FlyTestFailed();
  wire[25] ^= 0x01;

  // Flip a bit in the payload CRC -> must return BUNDLE_ERR_BAD_CRC
  wire[outLen - 2] ^= 0x01;
  if(FlyBundleDecode(&dec, wire, outLen, NULL) != BUNDLE_ERR_BAD_CRC)
    FlyTestFailed();
  wire[outLen - 2] ^= 0x01;

  // Output buffer too small
  if(FlyBundleEncode(wire, outLen - 1, NULL, &b) != BUNDLE_ERR_TOO_SMALL)
    FlyTestFailed();

  // Bad version
  b.version = 6;
  if(FlyBundleEncode(wire, sizeof(wire), NULL, &b) != BUNDLE_ERR_BAD_VERSION)
    FlyTestFailed();
  b.version = FLY_BUNDLE_VERSION;

  // Creation time 0 without Bundle Age block must fail (RFC 9171 section 4.4.2)
  b.timestamp.dtnTime = 0;
  if(FlyBundleEncode(wire, sizeof(wire), NULL, &b) != BUNDLE_ERR_BAD_BLOCK)
    FlyTestFailed();
  b.timestamp.dtnTime = 1000;

  // Admin record with status report flag must fail (RFC 9171 section 4.2.3)
  b.flags = BUNDLE_FLAG_ADMIN_RECORD | BUNDLE_FLAG_REPORT_DELIVERY;
  if(FlyBundleEncode(wire, sizeof(wire), NULL, &b) != BUNDLE_ERR_BAD_FLAGS)
    FlyTestFailed();

  // Anonymous source without DO_NOT_FRAGMENT must fail (RFC 9171 section 4.2.3)
  b.flags = 0;
  FlyBundleEidSetNone(&b.src);
  if(FlyBundleEncode(wire, sizeof(wire), NULL, &b) != BUNDLE_ERR_BAD_FLAGS)
    FlyTestFailed();

  // NULL arguments
  if(FlyBundleEncode(NULL, sizeof(wire), NULL, &b) != BUNDLE_ERR_BAD_ARG)
    FlyTestFailed();
  if(FlyBundleDecode(NULL, wire, outLen, NULL) != BUNDLE_ERR_BAD_ARG)
    FlyTestFailed();

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Compare two EIDs of any supported scheme (dtn:, dtn:none, ipn:).
  @return TRUE if both EIDs are the same
*///-----------------------------------------------------------------------------------------------
static bool_t EidSame(const bundleEid_t *pA, const bundleEid_t *pB)
{
  if(pA->scheme != pB->scheme)
    return FALSE;
  if(pA->scheme == BUNDLE_SCHEME_IPN)
    return ((pA->node == pB->node) && (pA->service == pB->service)) ? TRUE : FALSE;
  if(pA->fNone != pB->fNone)
    return FALSE;
  if(pA->fNone)
    return TRUE;
  return (strcmp(pA->szSsp, pB->szSsp) == 0) ? TRUE : FALSE;
}

/*!------------------------------------------------------------------------------------------------
  Count how many times a byte sequence appears in a buffer.
  @return number of occurrences (overlapping matches count separately)
*///-----------------------------------------------------------------------------------------------
static unsigned CountBytes(const uint8_t *pBuf, size_t len, const uint8_t *pNeedle, size_t nLen)
{
  unsigned  count = 0;
  size_t    i;

  if((nLen == 0) || (len < nLen))
    return 0;
  for(i = 0; i + nLen <= len; ++i)
  {
    if(memcmp(pBuf + i, pNeedle, nLen) == 0)
      count++;
  }
  return count;
}

/*!------------------------------------------------------------------------------------------------
  Append the shortest CBOR unsigned integer encoding of v to pOut[pos..], bounds checked.
  @return new position, or 0 on overflow (position 0 is never a valid result after a header byte)
*///-----------------------------------------------------------------------------------------------
static size_t PutCborUint(uint8_t *pOut, size_t size, size_t pos, uint64_t v)
{
  unsigned  n;
  unsigned  i;

  if(v < 24)
  {
    if(pos + 1 > size)
      return 0;
    pOut[pos++] = (uint8_t)v;
    return pos;
  }
  if(v <= 0xFFU)
    n = 1;
  else if(v <= 0xFFFFU)
    n = 2;
  else if(v <= 0xFFFFFFFFULL)
    n = 4;
  else
    n = 8;

  if(pos + 1 + n > size)
    return 0;
  pOut[pos++] = (uint8_t)((n == 1) ? 0x18 : (n == 2) ? 0x19 : (n == 4) ? 0x1a : 0x1b);
  for(i = 0; i < n; ++i)
    pOut[pos++] = (uint8_t)(v >> ((n - 1 - i) * 8));
  return pos;
}

/*!------------------------------------------------------------------------------------------------
  Build the expected CBOR encoding of an EID (RFC 9171 section 4.2.5.1) independently of
  FlyBundle: ipn [2, [node, service]], dtn:none [1, 0], dtn [1, tstr SSP].
  @return encoded length, or 0 on error
*///-----------------------------------------------------------------------------------------------
static size_t ExpectedEid(uint8_t *pOut, size_t size, const bundleEid_t *pEid)
{
  size_t  pos = 0;

  if(size < 3)
    return 0;
  if(pEid->scheme == BUNDLE_SCHEME_IPN)
  {
    pOut[pos++] = 0x82;
    pOut[pos++] = 0x02;
    pOut[pos++] = 0x82;
    pos = PutCborUint(pOut, size, pos, pEid->node);
    if(pos == 0)
      return 0;
    return PutCborUint(pOut, size, pos, pEid->service);
  }
  if(pEid->scheme == BUNDLE_SCHEME_DTN)
  {
    pOut[pos++] = 0x82;
    pOut[pos++] = 0x01;
    if(pEid->fNone)
    {
      pOut[pos++] = 0x00;
      return pos;
    }
    {
      size_t len = strlen(pEid->szSsp);
      if((len > 23) || (pos + 1 + len > size))
        return 0;
      pOut[pos++] = (uint8_t)(0x60 | len);
      memcpy(pOut + pos, pEid->szSsp, len);
      return pos + len;
    }
  }
  return 0;
}

/*!------------------------------------------------------------------------------------------------
  Encode pBundle, require a successful decode of the whole encoding, and check dst, src,
  reportTo and (if present) prevNode round-trip exactly. Also check that each EID appears on the
  wire in its expected CBOR form.

  FlyTestFailed() cannot be used here because it jumps to the caller's TestEnd label, so the
  caller fails the test when this returns FALSE.

  @param    pBundle     bundle to round-trip
  @param    szWhere     label for failure messages
  @return   TRUE if encode, decode, round-trip and wire checks all passed
*///-----------------------------------------------------------------------------------------------
static bool_t EidRoundTrip(const flyBundle_t *pBundle, const char *szWhere)
{
  const bundleEid_t  *apEid[4];
  unsigned            nEid = 3;
  unsigned            i;
  flyBundle_t         dec;
  uint8_t             wire[1024];
  uint8_t             exp[96];
  size_t              expLen;
  size_t              outLen = 0;
  size_t              consumed = 0;
  bundleErr_t         err;
  bool_t              ok = TRUE;

  apEid[0] = &pBundle->dst;
  apEid[1] = &pBundle->src;
  apEid[2] = &pBundle->reportTo;
  if(pBundle->fHasPrevNode)
    apEid[nEid++] = &pBundle->prevNode;

  err = FlyBundleEncode(wire, sizeof(wire), &outLen, pBundle);
  if(err != BUNDLE_ERR_NONE)
  {
    FlyLogPrintf("%s: encode failed: %s\n", szWhere, FlyBundleErrStr(err));
    return FALSE;
  }

  err = FlyBundleDecode(&dec, wire, outLen, &consumed);
  if((err != BUNDLE_ERR_NONE) || (consumed != outLen))
  {
    FlyLogPrintf("%s: decode failed: %s (consumed %zu of %zu)\n", szWhere,
      FlyBundleErrStr(err), consumed, outLen);
    return FALSE;
  }

  if(!EidSame(&dec.dst, &pBundle->dst))
  {
    FlyLogPrintf("%s: dst mismatch\n", szWhere);
    ok = FALSE;
  }
  if(!EidSame(&dec.src, &pBundle->src))
  {
    FlyLogPrintf("%s: src mismatch\n", szWhere);
    ok = FALSE;
  }
  if(!EidSame(&dec.reportTo, &pBundle->reportTo))
  {
    FlyLogPrintf("%s: reportTo mismatch\n", szWhere);
    ok = FALSE;
  }
  if(pBundle->fHasPrevNode)
  {
    if(!dec.fHasPrevNode || !EidSame(&dec.prevNode, &pBundle->prevNode))
    {
      FlyLogPrintf("%s: prevNode mismatch\n", szWhere);
      ok = FALSE;
    }
  }
  else if(dec.fHasPrevNode)
  {
    FlyLogPrintf("%s: unexpected prevNode\n", szWhere);
    ok = FALSE;
  }

  // Wire check: each expected EID encoding must appear (ipn EIDs are also inside prevNode)
  for(i = 0; i < nEid; ++i)
  {
    expLen = ExpectedEid(exp, sizeof(exp), apEid[i]);
    if((expLen == 0) || (CountBytes(wire, outLen, exp, expLen) == 0))
    {
      FlyLogPrintf("%s: EID %u not found on wire in expected CBOR form\n", szWhere, i);
      ok = FALSE;
    }
  }

  return ok;
}

/*!------------------------------------------------------------------------------------------------
  Test endpoint IDs (RFC 9171 section 4.2.5.1):
  1. ipn: node and service IDs in every CBOR unsigned integer width (inline, 1, 2, 4 and 8 byte
     arguments, up to UINT64_MAX), in dst, src, reportTo and the Previous Node block.
  2. dtn: EIDs, including dtn:none.
  3. Mixed dtn: and ipn: EIDs in the same bundle.
*///-----------------------------------------------------------------------------------------------
void TcBundleEids(void)
{
  // One value from each CBOR unsigned integer width, plus the top of each width
  static const uint64_t aVals[] =
  {
    0ULL, 1ULL, 23ULL,                          // inline (0..23)
    24ULL, 255ULL,                              // 1-byte argument
    256ULL, 0x1234ULL, 65535ULL,                // 2-byte argument
    65536ULL, 0x12345678ULL, 0xFFFFFFFFULL,     // 4-byte argument
    0x100000000ULL, 0x123456789ABCDEF0ULL,      // 8-byte argument
    UINT64_MAX                                  // 8-byte argument, largest
  };
  static const uint8_t  aPayload[] = "eid test";
  flyBundle_t           b;
  unsigned              i;
  unsigned              j;
  unsigned              n = (unsigned)NumElements(aVals);
  char                  szWhere[64];

  FlyTestBegin();

  // 1a. Pure ipn: bundles. dst/src/reportTo use different values from the table each time.
  for(i = 0; i < n; ++i)
  {
    FlyBundleInit(&b);
    b.crcType           = BUNDLE_CRC_NONE;
    b.timestamp.dtnTime = 850948695935LL;
    b.pPayload          = aPayload;
    b.payloadLen        = sizeof(aPayload) - 1;
    FlyBundleEidSetIpn(&b.dst, aVals[i], aVals[(i + 1) % n]);
    FlyBundleEidSetIpn(&b.src, aVals[(i + 2) % n], aVals[(i + 3) % n]);
    FlyBundleEidSetIpn(&b.reportTo, aVals[(i + 4) % n], aVals[(i + 5) % n]);
    snprintf(szWhere, sizeof(szWhere), "ipn combo %u", i);
    if(!EidRoundTrip(&b, szWhere))
      FlyTestFailed();
  }

  // 1b. Same node and service value in every field, for each table value
  for(i = 0; i < n; ++i)
  {
    FlyBundleInit(&b);
    b.crcType           = BUNDLE_CRC_16;
    b.timestamp.dtnTime = 1000;
    b.pPayload          = aPayload;
    b.payloadLen        = sizeof(aPayload) - 1;
    FlyBundleEidSetIpn(&b.dst, aVals[i], aVals[i]);
    FlyBundleEidSetIpn(&b.src, aVals[i], aVals[n - 1 - i]);
    FlyBundleEidSetIpn(&b.reportTo, aVals[n - 1 - i], aVals[i]);
    b.fHasPrevNode      = TRUE;
    b.prevNodeCrcType   = BUNDLE_CRC_32C;
    FlyBundleEidSetIpn(&b.prevNode, aVals[n - 1 - i], aVals[n - 1 - i]);
    snprintf(szWhere, sizeof(szWhere), "ipn same %u", i);
    if(!EidRoundTrip(&b, szWhere))
      FlyTestFailed();
  }

  // 1c. Every pair of widths across node and service in dst, with prevNode swapped
  for(i = 0; i < n; ++i)
  {
    for(j = 0; j < n; ++j)
    {
      FlyBundleInit(&b);
      b.crcType           = BUNDLE_CRC_32C;
      b.timestamp.dtnTime = 2000;
      b.pPayload          = aPayload;
      b.payloadLen        = sizeof(aPayload) - 1;
      FlyBundleEidSetIpn(&b.dst, aVals[i], aVals[j]);
      FlyBundleEidSetIpn(&b.src, aVals[j], aVals[i]);
      FlyBundleEidSetIpn(&b.reportTo, aVals[i], aVals[i]);
      b.fHasPrevNode      = TRUE;
      FlyBundleEidSetIpn(&b.prevNode, aVals[j], aVals[j]);
      snprintf(szWhere, sizeof(szWhere), "ipn pair %u/%u", i, j);
      if(!EidRoundTrip(&b, szWhere))
      FlyTestFailed();
    }
  }

  // 1d. Exact wire check for the largest ipn EID: dst = ipn:UINT64_MAX.UINT64_MAX
  {
    static const uint8_t aMaxEid[] =
    {
      0x82, 0x02, 0x82,
      0x1b, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
      0x1b, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
    };
    flyBundle_t dec;
    uint8_t     wire[256];
    size_t      outLen = 0;

    FlyBundleInit(&b);
    b.crcType           = BUNDLE_CRC_NONE;
    b.timestamp.dtnTime = 1000;
    b.pPayload          = aPayload;
    b.payloadLen        = sizeof(aPayload) - 1;
    FlyBundleEidSetIpn(&b.dst, UINT64_MAX, UINT64_MAX);
    FlyBundleEidSetIpn(&b.src, 1, 1);
    FlyBundleEidSetIpn(&b.reportTo, 1, 0);
    if(FlyBundleEncode(wire, sizeof(wire), &outLen, &b) != BUNDLE_ERR_NONE)
      FlyTestFailed();
    if(CountBytes(wire, outLen, aMaxEid, sizeof(aMaxEid)) != 1)
      FlyTestFailed();
    if((FlyBundleDecode(&dec, wire, outLen, NULL) != BUNDLE_ERR_NONE) ||
       (dec.dst.node != UINT64_MAX) || (dec.dst.service != UINT64_MAX))
      FlyTestFailed();
  }

  // 2a. Pure dtn: bundle
  FlyBundleInit(&b);
  b.crcType           = BUNDLE_CRC_16;
  b.timestamp.dtnTime = 3000;
  b.pPayload          = aPayload;
  b.payloadLen        = sizeof(aPayload) - 1;
  if(!FlyBundleEidSetDtn(&b.dst, "//mars-relay/telemetry"))
    FlyTestFailed();
  if(!FlyBundleEidSetDtn(&b.src, "//earth-ground/cmd"))
    FlyTestFailed();
  if(!FlyBundleEidSetDtn(&b.reportTo, "//earth-ground/reports"))
    FlyTestFailed();
  b.fHasPrevNode = TRUE;
  if(!FlyBundleEidSetDtn(&b.prevNode, "//lunar-gateway/"))
    FlyTestFailed();
  if(!EidRoundTrip(&b, "dtn pure"))
    FlyTestFailed();

  // 2b. dtn: with dtn:none report-to and dtn:none previous node
  FlyBundleInit(&b);
  b.crcType           = BUNDLE_CRC_NONE;
  b.timestamp.dtnTime = 3000;
  b.pPayload          = aPayload;
  b.payloadLen        = sizeof(aPayload) - 1;
  if(!FlyBundleEidSetDtn(&b.dst, "//node-a/"))
    FlyTestFailed();
  if(!FlyBundleEidSetDtn(&b.src, "//node-b/app"))
    FlyTestFailed();
  FlyBundleEidSetNone(&b.reportTo);
  b.fHasPrevNode = TRUE;
  FlyBundleEidSetNone(&b.prevNode);
  if(!EidRoundTrip(&b, "dtn none"))
    FlyTestFailed();

  // 2c. Anonymous source dtn:none (requires the do-not-fragment flag)
  FlyBundleInit(&b);
  b.flags             = BUNDLE_FLAG_DO_NOT_FRAGMENT;
  b.crcType           = BUNDLE_CRC_32C;
  b.timestamp.dtnTime = 3000;
  b.pPayload          = aPayload;
  b.payloadLen        = sizeof(aPayload) - 1;
  if(!FlyBundleEidSetDtn(&b.dst, "//node-a/service"))
    FlyTestFailed();
  FlyBundleEidSetNone(&b.src);
  FlyBundleEidSetNone(&b.reportTo);
  if(!EidRoundTrip(&b, "dtn anonymous"))
    FlyTestFailed();

  // 3a. dtn: src -> multi-byte ipn: dst, dtn: reportTo, multi-byte ipn: prevNode
  FlyBundleInit(&b);
  b.crcType           = BUNDLE_CRC_16;
  b.timestamp.dtnTime = 4000;
  b.pPayload          = aPayload;
  b.payloadLen        = sizeof(aPayload) - 1;
  FlyBundleEidSetIpn(&b.dst, 0x100000000ULL, 0x12345678ULL);
  if(!FlyBundleEidSetDtn(&b.src, "//earth-ground/cmd"))
    FlyTestFailed();
  if(!FlyBundleEidSetDtn(&b.reportTo, "//earth-ground/reports"))
    FlyTestFailed();
  b.fHasPrevNode = TRUE;
  b.prevNodeCrcType = BUNDLE_CRC_16;
  FlyBundleEidSetIpn(&b.prevNode, 0x123456789ABCDEF0ULL, 65536ULL);
  if(!EidRoundTrip(&b, "mixed dtn src"))
    FlyTestFailed();

  // 3b. multi-byte ipn: src -> dtn: dst, ipn: reportTo, dtn: prevNode
  FlyBundleInit(&b);
  b.crcType           = BUNDLE_CRC_32C;
  b.timestamp.dtnTime = 4000;
  b.pPayload          = aPayload;
  b.payloadLen        = sizeof(aPayload) - 1;
  if(!FlyBundleEidSetDtn(&b.dst, "//mars-relay/telemetry"))
    FlyTestFailed();
  FlyBundleEidSetIpn(&b.src, UINT64_MAX, 0xFFFFFFFFULL);
  FlyBundleEidSetIpn(&b.reportTo, 0x1234ULL, 256ULL);
  b.fHasPrevNode = TRUE;
  if(!FlyBundleEidSetDtn(&b.prevNode, "//lunar-gateway/fwd"))
    FlyTestFailed();
  if(!EidRoundTrip(&b, "mixed ipn src"))
    FlyTestFailed();

  // 3c. ipn: dst, dtn: src, dtn:none reportTo, multi-byte ipn: prevNode
  FlyBundleInit(&b);
  b.crcType           = BUNDLE_CRC_NONE;
  b.timestamp.dtnTime = 4000;
  b.pPayload          = aPayload;
  b.payloadLen        = sizeof(aPayload) - 1;
  FlyBundleEidSetIpn(&b.dst, 4294967296ULL, UINT64_MAX);
  if(!FlyBundleEidSetDtn(&b.src, "//node-b/app"))
    FlyTestFailed();
  FlyBundleEidSetNone(&b.reportTo);
  b.fHasPrevNode = TRUE;
  FlyBundleEidSetIpn(&b.prevNode, 255ULL, 24ULL);
  if(!EidRoundTrip(&b, "mixed none report"))
    FlyTestFailed();

  FlyTestEnd();
}

int main(int argc, const char *argv[])
{
  const char        szName[] = "test_bundle";
  const sTestCase_t aTestCases[] =
  {
    { "TcBundleCrc",          TcBundleCrc, NULL },
    { "TcBundleExampleWire",  TcBundleExampleWire, NULL },
    { "TcBundleFullFeatures", TcBundleFullFeatures, NULL },
    { "TcBundleErrors",       TcBundleErrors, NULL },
    { "TcBundleEids",         TcBundleEids, NULL }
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
