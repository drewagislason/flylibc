/**************************************************************************************************
  FlyBundle.c - RFC 9171 Bundle Protocol Version 7 encoder and decoder
  Copyright (c) 2026 Drew Gislason
  license: MIT <https://mit-license.org>
*///***********************************************************************************************
#include "FlyBundle.h"
#include "FlyCbor.h"
#include "FlyDecode.h"

/*!
  @defgroup FlyBundle Encodes and decodes Bundles for a Delay-Tolerant Network

  Bundles are encoded in CBOR per Bundle Protocol Version 7:
  <https://www.rfc-editor.org/rfc/rfc9171.html> and its verified/reported errata
  (including Errata 8043 on CRC zeroing of value bytes only and Errata 8645 on definite-length
  byte strings for canonical block data).

  Features:
  * Embeddable: zero heap allocations, zero-copy payload and extension block decoding
  * Full primary block support: dtn: (including dtn:none) and ipn: EIDs, fragmentation fields,
    control flags validation, CRC-16 X.25 and CRC-32C Castagnoli
  * Standard extension blocks: Previous Node (6), Bundle Age (7), Hop Count (10), plus generic
    extension blocks
  * Mandatory Payload Block (type 1, block number 1, always last)

  Example wire encoding (ipn:1.1 -> ipn:2.1, report-to ipn:1.0, payload "Hello World"):
  ```
  9f                          indefinite-length array (the bundle)
    89                        primary block: array of 9 items
      07                      version = 7
      00                      bundle flags = 0
      01                      CRC type = 1 (CRC-16)
      82 02 82 02 01          destination = ipn:2.1
      82 02 82 01 01          source = ipn:1.1
      82 02 82 01 00          report-to = ipn:1.0
      82 1b 00 00 00 c6 20 7e a7 7f 00
                              creation timestamp = [850948695935, 0]
      1a 05 26 5c 00          lifetime = 86400000 ms (24 hours)
      42 bd c9                CRC-16 = 0xbdc9
    85                        payload block: array of 5 items
      01                      block type = 1 (payload)
      01                      block number = 1
      00                      block flags = 0
      00                      CRC type = 0 (no CRC)
      4b 48 65 6c 6c 6f 20 57 6f 72 6c 64
                              payload = 11 bytes, "Hello World"
  ff                          break (end of bundle)
  ```
*/

#define BUNDLE_CBOR_INDEF_ARRAY   0x9FU
#define BUNDLE_CBOR_BREAK         0xFFU

#define BUNDLE_FLAG_REPORT_MASK   (BUNDLE_FLAG_REPORT_RECEPTION  | \
                                   BUNDLE_FLAG_REPORT_FORWARDING | \
                                   BUNDLE_FLAG_REPORT_DELIVERY   | \
                                   BUNDLE_FLAG_REPORT_DELETION)

// Maximum tracked unique block numbers during encode/decode
#define BUNDLE_MAX_TRACKED_BLKS   (FLY_BUNDLE_MAX_EXT_BLOCKS + 5)

/*-------------------------------------------------------------------------------------------------
  Incremental CRC-16 X.25 update (poly 0x8408 reflected, init 0xFFFF, xorout 0xFFFF).
-------------------------------------------------------------------------------------------------*/
static uint16_t Crc16Update(uint16_t crc, const uint8_t *pData, size_t len)
{
  size_t i;
  unsigned bit;

  for(i = 0; i < len; ++i)
  {
    crc ^= (uint16_t)pData[i];
    for(bit = 0; bit < 8; ++bit)
    {
      if(crc & 1U)
        crc = (uint16_t)((crc >> 1) ^ 0x8408U);
      else
        crc = (uint16_t)(crc >> 1);
    }
  }
  return crc;
}

/*-------------------------------------------------------------------------------------------------
  Incremental CRC-32C Castagnoli update (poly 0x82F63B78 reflected, init 0xFFFFFFFF, xorout ~0).
-------------------------------------------------------------------------------------------------*/
static uint32_t Crc32cUpdate(uint32_t crc, const uint8_t *pData, size_t len)
{
  size_t i;
  unsigned bit;

  for(i = 0; i < len; ++i)
  {
    crc ^= (uint32_t)pData[i];
    for(bit = 0; bit < 8; ++bit)
    {
      if(crc & 1U)
        crc = (crc >> 1) ^ 0x82F63B78UL;
      else
        crc >>= 1;
    }
  }
  return crc;
}

/*!-----------------------------------------------------------------------------------------------
  Compute standard X.25 CRC-16 (RFC 9171 section 4.2.1, CRC type 1).

  @param    pData     pointer to input bytes (may be NULL if len == 0)
  @param    len       number of input bytes
  @return   16-bit X.25 CRC value
*///-----------------------------------------------------------------------------------------------
uint16_t FlyBundleCrc16(const uint8_t *pData, size_t len)
{
  uint16_t crc = 0xFFFFU;
  if((pData != NULL) && (len > 0))
    crc = Crc16Update(crc, pData, len);
  return (uint16_t)(crc ^ 0xFFFFU);
}

/*!-----------------------------------------------------------------------------------------------
  Compute standard CRC-32C Castagnoli (RFC 9171 section 4.2.1, CRC type 2).

  @param    pData     pointer to input bytes (may be NULL if len == 0)
  @param    len       number of input bytes
  @return   32-bit CRC-32C value
*///-----------------------------------------------------------------------------------------------
uint32_t FlyBundleCrc32c(const uint8_t *pData, size_t len)
{
  uint32_t crc = 0xFFFFFFFFUL;
  if((pData != NULL) && (len > 0))
    crc = Crc32cUpdate(crc, pData, len);
  return crc ^ 0xFFFFFFFFUL;
}

/*!-----------------------------------------------------------------------------------------------
  Return a human-readable string describing a bundleErr_t error code.

  @param    err       error code
  @return   static NUL-terminated string
*///-----------------------------------------------------------------------------------------------
const char *FlyBundleErrStr(bundleErr_t err)
{
  switch(err)
  {
    case BUNDLE_ERR_NONE:            return "none";
    case BUNDLE_ERR_BAD_ARG:         return "bad argument";
    case BUNDLE_ERR_TOO_SMALL:       return "buffer too small";
    case BUNDLE_ERR_NOT_CBOR:        return "malformed CBOR";
    case BUNDLE_ERR_BAD_VERSION:     return "unsupported bundle version";
    case BUNDLE_ERR_BAD_FLAGS:       return "invalid bundle flags";
    case BUNDLE_ERR_BAD_CRC_TYPE:    return "invalid CRC type";
    case BUNDLE_ERR_BAD_CRC:         return "CRC mismatch";
    case BUNDLE_ERR_BAD_NET:         return "unsupported EID scheme";
    case BUNDLE_ERR_BAD_NODE:        return "malformed EID";
    case BUNDLE_ERR_BAD_BLOCK:       return "invalid block";
    case BUNDLE_ERR_NO_PAYLOAD:      return "missing payload block";
    case BUNDLE_ERR_TOO_MANY_BLOCKS: return "too many extension blocks";
    default:                         return "unknown error";
  }
}

/*!-----------------------------------------------------------------------------------------------
  Set an EID to the ipn: URI scheme (ipn:node.service).

  @param    pEid      EID struct to initialize
  @param    node      ipn node number
  @param    service   ipn service number
  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyBundleEidSetIpn(bundleEid_t *pEid, uint64_t node, uint64_t service)
{
  if(pEid == NULL)
    return;
  memset(pEid, 0, sizeof(*pEid));
  pEid->scheme  = BUNDLE_SCHEME_IPN;
  pEid->fNone   = FALSE;
  pEid->node    = node;
  pEid->service = service;
}

/*!-----------------------------------------------------------------------------------------------
  Set an EID to the null endpoint "dtn:none" (CBOR [1, 0]).

  @param    pEid      EID struct to initialize
  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyBundleEidSetNone(bundleEid_t *pEid)
{
  if(pEid == NULL)
    return;
  memset(pEid, 0, sizeof(*pEid));
  pEid->scheme = BUNDLE_SCHEME_DTN;
  pEid->fNone  = TRUE;
}

/*!-----------------------------------------------------------------------------------------------
  Set an EID to the dtn: URI scheme with scheme-specific part szSsp (e.g., "//node1/app").

  If szSsp is NULL or "none", sets the null endpoint dtn:none ([1, 0]). Fails if szSsp is empty
  or does not fit in FLY_BUNDLE_DTN_MAX bytes (including NUL).

  @param    pEid      EID struct to initialize
  @param    szSsp     scheme-specific part (without leading "dtn:"), or NULL/"none" for dtn:none
  @return   TRUE if set, FALSE if pEid is NULL or szSsp is empty or too long
*///-----------------------------------------------------------------------------------------------
bool_t FlyBundleEidSetDtn(bundleEid_t *pEid, const char *szSsp)
{
  size_t len;

  if(pEid == NULL)
    return FALSE;

  if((szSsp == NULL) || (strcmp(szSsp, "none") == 0))
  {
    FlyBundleEidSetNone(pEid);
    return TRUE;
  }

  len = strlen(szSsp);
  if((len == 0) || (len >= sizeof(pEid->szSsp)))
    return FALSE;

  memset(pEid, 0, sizeof(*pEid));
  pEid->scheme = BUNDLE_SCHEME_DTN;
  pEid->fNone  = FALSE;
  memcpy(pEid->szSsp, szSsp, len + 1);
  return TRUE;
}

/*!-----------------------------------------------------------------------------------------------
  Tell whether an EID is the null endpoint dtn:none.

  @param    pEid      EID struct to test
  @return   TRUE if pEid represents dtn:none, FALSE otherwise
*///-----------------------------------------------------------------------------------------------
bool_t FlyBundleEidIsNone(const bundleEid_t *pEid)
{
  if(pEid == NULL)
    return FALSE;
  return ((pEid->scheme == BUNDLE_SCHEME_DTN) && pEid->fNone) ? TRUE : FALSE;
}

/*!-----------------------------------------------------------------------------------------------
  Initialize a flyBundle_t structure to safe RFC 9171 defaults:
  version = 7, crcType = BUNDLE_CRC_16, dst/src/reportTo = dtn:none,
  lifetime = FLY_BUNDLE_DEFAULT_LIFETIME (24 hours), payloadCrcType = BUNDLE_CRC_NONE.

  @param    pBundle   bundle struct to initialize
  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyBundleInit(flyBundle_t *pBundle)
{
  if(pBundle == NULL)
    return;
  memset(pBundle, 0, sizeof(*pBundle));
  pBundle->version        = FLY_BUNDLE_VERSION;
  pBundle->crcType        = BUNDLE_CRC_16;
  pBundle->lifetime       = FLY_BUNDLE_DEFAULT_LIFETIME;
  pBundle->payloadCrcType = BUNDLE_CRC_NONE;
  FlyBundleEidSetNone(&pBundle->dst);
  FlyBundleEidSetNone(&pBundle->src);
  FlyBundleEidSetNone(&pBundle->reportTo);
}

/*-------------------------------------------------------------------------------------------------
  Validate CRC type code (0, 1, or 2).
-------------------------------------------------------------------------------------------------*/
static bool_t IsValidCrcType(uint64_t crcType)
{
  return (crcType <= (uint64_t)BUNDLE_CRC_32C) ? TRUE : FALSE;
}

/*-------------------------------------------------------------------------------------------------
  Return CRC byte length for a valid CRC type (0, 2, or 4).
-------------------------------------------------------------------------------------------------*/
static size_t CrcByteLen(bundleCrcType_t crcType)
{
  if(crcType == BUNDLE_CRC_16)
    return 2;
  if(crcType == BUNDLE_CRC_32C)
    return 4;
  return 0;
}

/*-------------------------------------------------------------------------------------------------
  Validate RFC 9171 section 4.2.3 bundle processing control flag rules.
-------------------------------------------------------------------------------------------------*/
static bundleErr_t ValidateBundleFlags(uint64_t flags, const bundleEid_t *pSrc)
{
  // Cannot be both fragmented and marked "must not be fragmented"
  if((flags & BUNDLE_FLAG_IS_FRAGMENT) && (flags & BUNDLE_FLAG_DO_NOT_FRAGMENT))
    return BUNDLE_ERR_BAD_FLAGS;

  // Administrative records must have all status report request flags cleared
  if((flags & BUNDLE_FLAG_ADMIN_RECORD) && (flags & BUNDLE_FLAG_REPORT_MASK))
    return BUNDLE_ERR_BAD_FLAGS;

  // Anonymous bundle (src == dtn:none) must not be fragmented and must have no status report flags
  if(FlyBundleEidIsNone(pSrc))
  {
    if(!(flags & BUNDLE_FLAG_DO_NOT_FRAGMENT))
      return BUNDLE_ERR_BAD_FLAGS;
    if(flags & BUNDLE_FLAG_IS_FRAGMENT)
      return BUNDLE_ERR_BAD_FLAGS;
    if(flags & BUNDLE_FLAG_REPORT_MASK)
      return BUNDLE_ERR_BAD_FLAGS;
  }

  return BUNDLE_ERR_NONE;
}

/*-------------------------------------------------------------------------------------------------
  Encode an EID into an open FlyCbor encoder.
-------------------------------------------------------------------------------------------------*/
static bundleErr_t EncodeEid(hFlyCbor_t hCbor, const bundleEid_t *pEid)
{
  if(pEid->scheme == BUNDLE_SCHEME_IPN)
  {
    if(FlyCborPutBegin(hCbor, FLYCBOR_ARRAY) == 0)
      return BUNDLE_ERR_TOO_SMALL;
    if(FlyCborPutUint(hCbor, BUNDLE_SCHEME_IPN) == 0)
      return BUNDLE_ERR_TOO_SMALL;
    if(FlyCborPutBegin(hCbor, FLYCBOR_ARRAY) == 0)
      return BUNDLE_ERR_TOO_SMALL;
    if(FlyCborPutUint(hCbor, pEid->node) == 0)
      return BUNDLE_ERR_TOO_SMALL;
    if(FlyCborPutUint(hCbor, pEid->service) == 0)
      return BUNDLE_ERR_TOO_SMALL;
    FlyCborPutEnd(hCbor, FLYCBOR_ARRAY);
    FlyCborPutEnd(hCbor, FLYCBOR_ARRAY);
    return BUNDLE_ERR_NONE;
  }
  else if(pEid->scheme == BUNDLE_SCHEME_DTN)
  {
    if(FlyCborPutBegin(hCbor, FLYCBOR_ARRAY) == 0)
      return BUNDLE_ERR_TOO_SMALL;
    if(FlyCborPutUint(hCbor, BUNDLE_SCHEME_DTN) == 0)
      return BUNDLE_ERR_TOO_SMALL;
    if(pEid->fNone)
    {
      if(FlyCborPutUint(hCbor, 0) == 0)
        return BUNDLE_ERR_TOO_SMALL;
    }
    else
    {
      const char *pNul = (const char *)memchr(pEid->szSsp, '\0', sizeof(pEid->szSsp));
      size_t sspLen = (pNul != NULL) ? (size_t)(pNul - pEid->szSsp) : sizeof(pEid->szSsp);
      if((sspLen == 0) || (sspLen >= sizeof(pEid->szSsp)))
        return BUNDLE_ERR_BAD_NODE;
      if(FlyCborPutText(hCbor, (const uint8_t *)pEid->szSsp, sspLen) == 0)
        return BUNDLE_ERR_TOO_SMALL;
    }
    FlyCborPutEnd(hCbor, FLYCBOR_ARRAY);
    return BUNDLE_ERR_NONE;
  }

  return BUNDLE_ERR_BAD_NET;
}

/*-------------------------------------------------------------------------------------------------
  Decode an EID from pSrc[0..len-1], advancing *pConsumed.
-------------------------------------------------------------------------------------------------*/
static bundleErr_t DecodeEid(bundleEid_t *pEid, const uint8_t *pSrc, size_t len, size_t *pConsumed)
{
  size_t    pos = 0;
  size_t    n = 0;
  size_t    count = 0;
  uint64_t  scheme = 0;

  memset(pEid, 0, sizeof(*pEid));

  if((FlyCborGetType(pSrc, len) != FLYCBOR_ARRAY) ||
     !FlyCborGetCount(pSrc, len, &count, &n) ||
     (count != 2))
    return BUNDLE_ERR_BAD_NODE;
  pos += n;

  if(!FlyCborGetUint(pSrc + pos, len - pos, &scheme, &n))
    return BUNDLE_ERR_BAD_NODE;
  pos += n;

  if(scheme == BUNDLE_SCHEME_IPN)
  {
    size_t    ipnCount = 0;
    uint64_t  node = 0;
    uint64_t  service = 0;

    if((FlyCborGetType(pSrc + pos, len - pos) != FLYCBOR_ARRAY) ||
       !FlyCborGetCount(pSrc + pos, len - pos, &ipnCount, &n) ||
       (ipnCount != 2))
      return BUNDLE_ERR_BAD_NODE;
    pos += n;

    if(!FlyCborGetUint(pSrc + pos, len - pos, &node, &n))
      return BUNDLE_ERR_BAD_NODE;
    pos += n;

    if(!FlyCborGetUint(pSrc + pos, len - pos, &service, &n))
      return BUNDLE_ERR_BAD_NODE;
    pos += n;

    FlyBundleEidSetIpn(pEid, node, service);
  }
  else if(scheme == BUNDLE_SCHEME_DTN)
  {
    flyCborType_t sspType = FlyCborGetType(pSrc + pos, len - pos);
    if(sspType == FLYCBOR_UINT)
    {
      uint64_t val = 0;
      if(!FlyCborGetUint(pSrc + pos, len - pos, &val, &n) || (val != 0))
        return BUNDLE_ERR_BAD_NODE;
      pos += n;
      FlyBundleEidSetNone(pEid);
    }
    else if(sspType == FLYCBOR_TEXT)
    {
      const uint8_t  *pText = NULL;
      size_t          textLen = 0;
      if(!FlyCborGetText(pSrc + pos, len - pos, &pText, &textLen, &n))
        return BUNDLE_ERR_BAD_NODE;
      pos += n;
      if((textLen == 0) || (textLen >= sizeof(pEid->szSsp)))
        return BUNDLE_ERR_TOO_SMALL;
      pEid->scheme = BUNDLE_SCHEME_DTN;
      pEid->fNone  = FALSE;
      memcpy(pEid->szSsp, pText, textLen);
      pEid->szSsp[textLen] = '\0';
    }
    else
    {
      return BUNDLE_ERR_BAD_NODE;
    }
  }
  else
  {
    return BUNDLE_ERR_BAD_NET;
  }

  if(pConsumed != NULL)
    *pConsumed = pos;
  return BUNDLE_ERR_NONE;
}

/*-------------------------------------------------------------------------------------------------
  Patch the CRC value bytes at the end of a freshly encoded block whose CRC field was written as
  2 or 4 zero bytes (RFC 9171 section 4.2.2 and Errata 8043).
-------------------------------------------------------------------------------------------------*/
static void PatchBlockCrc(uint8_t *pBlock, size_t blockLen, bundleCrcType_t crcType)
{
  if(crcType == BUNDLE_CRC_16)
  {
    uint16_t crc = FlyBundleCrc16(pBlock, blockLen);
    FlyEncodeUint16(pBlock + blockLen - 2, 2, crc);
  }
  else if(crcType == BUNDLE_CRC_32C)
  {
    uint32_t crc = FlyBundleCrc32c(pBlock, blockLen);
    FlyEncodeUint32(pBlock + blockLen - 4, 4, crc);
  }
}

/*-------------------------------------------------------------------------------------------------
  Verify CRC of a decoded block without mutating pBlock (RFC 9171 Errata 8043: zero value bytes
  only; keep the CBOR byte string header byte unchanged).
-------------------------------------------------------------------------------------------------*/
static bundleErr_t VerifyBlockCrc(const uint8_t *pBlock, size_t blockLen,
                                  const uint8_t *pCrcBytes, size_t crcBytesLen,
                                  bundleCrcType_t crcType)
{
  static const uint8_t  aZero[4] = { 0, 0, 0, 0 };
  size_t                expectedLen = CrcByteLen(crcType);
  size_t                prefixLen;

  if(crcType == BUNDLE_CRC_NONE)
    return BUNDLE_ERR_NONE;

  if((crcBytesLen != expectedLen) || (blockLen < expectedLen))
    return BUNDLE_ERR_BAD_CRC;

  // pCrcBytes must be at the very end of the encoded block
  prefixLen = blockLen - expectedLen;
  if(pCrcBytes != (pBlock + prefixLen))
    return BUNDLE_ERR_BAD_CRC;

  if(crcType == BUNDLE_CRC_16)
  {
    uint16_t calc = 0xFFFFU;
    uint16_t got = 0;
    calc = Crc16Update(calc, pBlock, prefixLen);
    calc = Crc16Update(calc, aZero, 2);
    calc ^= 0xFFFFU;
    if(FlyDecodeUint16(&got, pCrcBytes, 2) == NULL)
      return BUNDLE_ERR_BAD_CRC;
    return (calc == got) ? BUNDLE_ERR_NONE : BUNDLE_ERR_BAD_CRC;
  }
  else if(crcType == BUNDLE_CRC_32C)
  {
    uint32_t calc = 0xFFFFFFFFUL;
    uint32_t got = 0;
    calc = Crc32cUpdate(calc, pBlock, prefixLen);
    calc = Crc32cUpdate(calc, aZero, 4);
    calc ^= 0xFFFFFFFFUL;
    if(FlyDecodeUint32(&got, pCrcBytes, 4) == NULL)
      return BUNDLE_ERR_BAD_CRC;
    return (calc == got) ? BUNDLE_ERR_NONE : BUNDLE_ERR_BAD_CRC;
  }

  return BUNDLE_ERR_BAD_CRC_TYPE;
}

/*-------------------------------------------------------------------------------------------------
  Encode one canonical block (RFC 9171 section 4.3.2 & Errata 8645) into pDst[0..maxLen-1].
-------------------------------------------------------------------------------------------------*/
static bundleErr_t EncodeCanonicalBlock(uint8_t *pDst, size_t maxLen, size_t *pOutLen,
                                        uint64_t type, uint64_t number, uint64_t flags,
                                        bundleCrcType_t crcType,
                                        const uint8_t *pData, size_t dataLen)
{
  static const uint8_t  aZero[4] = { 0, 0, 0, 0 };
  static const uint8_t  emptyByte = 0;
  flyCbor_t             cbor;
  size_t                crcLen;
  size_t                blockLen;

  if(!IsValidCrcType((uint64_t)crcType))
    return BUNDLE_ERR_BAD_CRC_TYPE;
  if((pData == NULL) && (dataLen > 0))
    return BUNDLE_ERR_BAD_ARG;

  if(!FlyCborInit(&cbor, pDst, maxLen))
    return BUNDLE_ERR_TOO_SMALL;

  if(FlyCborPutBegin(&cbor, FLYCBOR_ARRAY) == 0)
    return BUNDLE_ERR_TOO_SMALL;
  if(FlyCborPutUint(&cbor, type) == 0)
    return BUNDLE_ERR_TOO_SMALL;
  if(FlyCborPutUint(&cbor, number) == 0)
    return BUNDLE_ERR_TOO_SMALL;
  if(FlyCborPutUint(&cbor, flags) == 0)
    return BUNDLE_ERR_TOO_SMALL;
  if(FlyCborPutUint(&cbor, (uint64_t)crcType) == 0)
    return BUNDLE_ERR_TOO_SMALL;
  if(FlyCborPutBytes(&cbor, (dataLen > 0) ? pData : &emptyByte, dataLen) == 0)
    return BUNDLE_ERR_TOO_SMALL;

  crcLen = CrcByteLen(crcType);
  if(crcLen > 0)
  {
    if(FlyCborPutBytes(&cbor, aZero, crcLen) == 0)
      return BUNDLE_ERR_TOO_SMALL;
  }

  FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);

  blockLen = FlyCborLen(&cbor);
  if(blockLen == 0)
    return BUNDLE_ERR_TOO_SMALL;

  if(crcLen > 0)
    PatchBlockCrc(pDst, blockLen, crcType);

  *pOutLen = blockLen;
  return BUNDLE_ERR_NONE;
}

/*-------------------------------------------------------------------------------------------------
  Helper: check whether blockNum is already in aNums[0..count-1].
-------------------------------------------------------------------------------------------------*/
static bool_t BlockNumExists(const uint64_t *aNums, unsigned count, uint64_t blockNum)
{
  unsigned i;
  for(i = 0; i < count; ++i)
  {
    if(aNums[i] == blockNum)
      return TRUE;
  }
  return FALSE;
}

/*-------------------------------------------------------------------------------------------------
  Pick the next unused block number >= 2 and record it in aUsed.
-------------------------------------------------------------------------------------------------*/
static uint64_t AllocBlockNum(uint64_t *aUsed, unsigned *pUsedCount)
{
  uint64_t candidate = 2;
  while(BlockNumExists(aUsed, *pUsedCount, candidate))
    candidate++;
  if(*pUsedCount < BUNDLE_MAX_TRACKED_BLKS)
    aUsed[(*pUsedCount)++] = candidate;
  return candidate;
}

/*!-----------------------------------------------------------------------------------------------
  Encode a flyBundle_t into CBOR wire format per RFC 9171 (BPv7).

  Produces an indefinite-length CBOR array (0x9f ... 0xff) containing the primary block, any
  configured extension blocks (Previous Node, Bundle Age, Hop Count, and generic aExtBlocks),
  and the mandatory payload block last. Automatically computes CRC-16 X.25 or CRC-32C for every
  block whose crcType is non-zero.

  @param    pDst          destination buffer
  @param    maxLen        size of pDst in bytes
  @param    pOutLen       optional pointer to receive encoded length in bytes (may be NULL)
  @param    pFromBundle   bundle to encode
  @return   BUNDLE_ERR_NONE on success, or a bundleErr_t error code
*///-----------------------------------------------------------------------------------------------
bundleErr_t FlyBundleEncode(uint8_t *pDst, size_t maxLen, size_t *pOutLen,
                            const flyBundle_t *pFromBundle)
{
  static const uint8_t  aZero[4] = { 0, 0, 0, 0 };
  flyCbor_t             cbor;
  bundleErr_t           err;
  size_t                pos = 0;
  size_t                blkLen = 0;
  size_t                crcLen;
  uint64_t              aUsedNums[BUNDLE_MAX_TRACKED_BLKS];
  unsigned              usedCount = 0;
  unsigned              i;

  if((pDst == NULL) || (pFromBundle == NULL))
    return BUNDLE_ERR_BAD_ARG;
  if(pOutLen != NULL)
    *pOutLen = 0;

  if(pFromBundle->version != FLY_BUNDLE_VERSION)
    return BUNDLE_ERR_BAD_VERSION;
  if(!IsValidCrcType((uint64_t)pFromBundle->crcType))
    return BUNDLE_ERR_BAD_CRC_TYPE;
  if(pFromBundle->timestamp.dtnTime < 0)
    return BUNDLE_ERR_BAD_ARG;
  if((pFromBundle->timestamp.dtnTime == FLY_DTN_TIME_UNKNOWN) && !pFromBundle->fHasBundleAge)
    return BUNDLE_ERR_BAD_BLOCK;
  if(pFromBundle->nExtBlocks > FLY_BUNDLE_MAX_EXT_BLOCKS)
    return BUNDLE_ERR_TOO_MANY_BLOCKS;

  err = ValidateBundleFlags(pFromBundle->flags, &pFromBundle->src);
  if(err != BUNDLE_ERR_NONE)
    return err;

  // Validate generic extension block numbers upfront (must be >= 2, unique, not payload)
  aUsedNums[usedCount++] = 1; // reserved for payload block
  for(i = 0; i < pFromBundle->nExtBlocks; ++i)
  {
    uint64_t num = pFromBundle->aExtBlocks[i].number;
    if((num < 2) || (pFromBundle->aExtBlocks[i].type == BUNDLE_BLK_PAYLOAD))
      return BUNDLE_ERR_BAD_BLOCK;
    if(BlockNumExists(aUsedNums, usedCount, num))
      return BUNDLE_ERR_BAD_BLOCK;
    if(usedCount < BUNDLE_MAX_TRACKED_BLKS)
      aUsedNums[usedCount++] = num;
  }

  // Opening indefinite-length array byte (0x9f)
  if(maxLen < 2)
    return BUNDLE_ERR_TOO_SMALL;
  pDst[pos++] = BUNDLE_CBOR_INDEF_ARRAY;

  // --- Primary Block (RFC 9171 section 4.3.1) ---
  if(!FlyCborInit(&cbor, pDst + pos, maxLen - pos))
    return BUNDLE_ERR_TOO_SMALL;

  if(FlyCborPutBegin(&cbor, FLYCBOR_ARRAY) == 0)
    return BUNDLE_ERR_TOO_SMALL;
  if(FlyCborPutUint(&cbor, pFromBundle->version) == 0)
    return BUNDLE_ERR_TOO_SMALL;
  if(FlyCborPutUint(&cbor, pFromBundle->flags) == 0)
    return BUNDLE_ERR_TOO_SMALL;
  if(FlyCborPutUint(&cbor, (uint64_t)pFromBundle->crcType) == 0)
    return BUNDLE_ERR_TOO_SMALL;

  err = EncodeEid(&cbor, &pFromBundle->dst);
  if(err != BUNDLE_ERR_NONE)
    return err;
  err = EncodeEid(&cbor, &pFromBundle->src);
  if(err != BUNDLE_ERR_NONE)
    return err;
  err = EncodeEid(&cbor, &pFromBundle->reportTo);
  if(err != BUNDLE_ERR_NONE)
    return err;

  // Creation timestamp: [dtnTime, seqNum]
  if(FlyCborPutBegin(&cbor, FLYCBOR_ARRAY) == 0)
    return BUNDLE_ERR_TOO_SMALL;
  if(FlyCborPutUint(&cbor, (uint64_t)pFromBundle->timestamp.dtnTime) == 0)
    return BUNDLE_ERR_TOO_SMALL;
  if(FlyCborPutUint(&cbor, pFromBundle->timestamp.seqNum) == 0)
    return BUNDLE_ERR_TOO_SMALL;
  FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);

  // Lifetime (ms)
  if(FlyCborPutUint(&cbor, pFromBundle->lifetime) == 0)
    return BUNDLE_ERR_TOO_SMALL;

  // Optional fragmentation fields
  if(pFromBundle->flags & BUNDLE_FLAG_IS_FRAGMENT)
  {
    if(FlyCborPutUint(&cbor, pFromBundle->fragOffset) == 0)
      return BUNDLE_ERR_TOO_SMALL;
    if(FlyCborPutUint(&cbor, pFromBundle->totalAppDataLen) == 0)
      return BUNDLE_ERR_TOO_SMALL;
  }

  // Optional CRC placeholder (value bytes zeroed per Errata 8043)
  crcLen = CrcByteLen(pFromBundle->crcType);
  if(crcLen > 0)
  {
    if(FlyCborPutBytes(&cbor, aZero, crcLen) == 0)
      return BUNDLE_ERR_TOO_SMALL;
  }

  FlyCborPutEnd(&cbor, FLYCBOR_ARRAY);

  blkLen = FlyCborLen(&cbor);
  if(blkLen == 0)
    return BUNDLE_ERR_TOO_SMALL;
  if(crcLen > 0)
    PatchBlockCrc(pDst + pos, blkLen, pFromBundle->crcType);
  pos += blkLen;

  // --- Standard Extension Block: Previous Node (type 6, RFC 9171 section 4.4.1) ---
  if(pFromBundle->fHasPrevNode)
  {
    uint8_t   eidBuf[FLY_BUNDLE_DTN_MAX + 24];
    flyCbor_t inner;
    uint64_t  blkNum = AllocBlockNum(aUsedNums, &usedCount);

    if(!FlyCborInit(&inner, eidBuf, sizeof(eidBuf)))
      return BUNDLE_ERR_TOO_SMALL;
    err = EncodeEid(&inner, &pFromBundle->prevNode);
    if(err != BUNDLE_ERR_NONE)
      return err;

    err = EncodeCanonicalBlock(pDst + pos, maxLen - pos, &blkLen,
      BUNDLE_BLK_PREV_NODE, blkNum, pFromBundle->prevNodeFlags,
      pFromBundle->prevNodeCrcType, eidBuf, FlyCborLen(&inner));
    if(err != BUNDLE_ERR_NONE)
      return err;
    pos += blkLen;
  }

  // --- Standard Extension Block: Bundle Age (type 7, RFC 9171 section 4.4.2) ---
  if(pFromBundle->fHasBundleAge)
  {
    uint8_t   ageBuf[16];
    flyCbor_t inner;
    uint64_t  blkNum = AllocBlockNum(aUsedNums, &usedCount);

    if(!FlyCborInit(&inner, ageBuf, sizeof(ageBuf)))
      return BUNDLE_ERR_TOO_SMALL;
    if(FlyCborPutUint(&inner, pFromBundle->bundleAge) == 0)
      return BUNDLE_ERR_TOO_SMALL;

    err = EncodeCanonicalBlock(pDst + pos, maxLen - pos, &blkLen,
      BUNDLE_BLK_BUNDLE_AGE, blkNum, pFromBundle->bundleAgeFlags,
      pFromBundle->bundleAgeCrcType, ageBuf, FlyCborLen(&inner));
    if(err != BUNDLE_ERR_NONE)
      return err;
    pos += blkLen;
  }

  // --- Standard Extension Block: Hop Count (type 10, RFC 9171 section 4.4.3) ---
  if(pFromBundle->fHasHopCount)
  {
    uint8_t   hopBuf[32];
    flyCbor_t inner;
    uint64_t  blkNum = AllocBlockNum(aUsedNums, &usedCount);

    if((pFromBundle->hopLimit < 1) || (pFromBundle->hopLimit > 255))
      return BUNDLE_ERR_BAD_BLOCK;

    if(!FlyCborInit(&inner, hopBuf, sizeof(hopBuf)))
      return BUNDLE_ERR_TOO_SMALL;
    if(FlyCborPutBegin(&inner, FLYCBOR_ARRAY) == 0)
      return BUNDLE_ERR_TOO_SMALL;
    if(FlyCborPutUint(&inner, pFromBundle->hopLimit) == 0)
      return BUNDLE_ERR_TOO_SMALL;
    if(FlyCborPutUint(&inner, pFromBundle->hopCount) == 0)
      return BUNDLE_ERR_TOO_SMALL;
    FlyCborPutEnd(&inner, FLYCBOR_ARRAY);

    err = EncodeCanonicalBlock(pDst + pos, maxLen - pos, &blkLen,
      BUNDLE_BLK_HOP_COUNT, blkNum, pFromBundle->hopCountFlags,
      pFromBundle->hopCountCrcType, hopBuf, FlyCborLen(&inner));
    if(err != BUNDLE_ERR_NONE)
      return err;
    pos += blkLen;
  }

  // --- Generic Extension Blocks ---
  for(i = 0; i < pFromBundle->nExtBlocks; ++i)
  {
    const bundleBlock_t *pBlk = &pFromBundle->aExtBlocks[i];
    err = EncodeCanonicalBlock(pDst + pos, maxLen - pos, &blkLen,
      pBlk->type, pBlk->number, pBlk->flags, pBlk->crcType, pBlk->pData, pBlk->dataLen);
    if(err != BUNDLE_ERR_NONE)
      return err;
    pos += blkLen;
  }

  // --- Mandatory Payload Block (type 1, block number 1, always last) ---
  err = EncodeCanonicalBlock(pDst + pos, maxLen - pos, &blkLen,
    BUNDLE_BLK_PAYLOAD, 1, pFromBundle->payloadFlags,
    pFromBundle->payloadCrcType, pFromBundle->pPayload, pFromBundle->payloadLen);
  if(err != BUNDLE_ERR_NONE)
    return err;
  pos += blkLen;

  // Closing CBOR break byte (0xff)
  if(pos >= maxLen)
    return BUNDLE_ERR_TOO_SMALL;
  pDst[pos++] = BUNDLE_CBOR_BREAK;

  if(pOutLen != NULL)
    *pOutLen = pos;
  return BUNDLE_ERR_NONE;
}

/*!-----------------------------------------------------------------------------------------------
  Decode a CBOR-encoded RFC 9171 (BPv7) bundle from pSrc[0..len-1] into pToBundle.

  Zero-copy and heap-free: pToBundle->pPayload and any generic aExtBlocks[i].pData point directly
  into pSrc, which must remain valid while those pointers are used. Verifies CRC-16 X.25 and
  CRC-32C on every block with a non-zero CRC type, and enforces RFC 9171 structural rules.

  @param    pToBundle     receives decoded bundle fields
  @param    pSrc          source CBOR bundle bytes
  @param    len           number of bytes available in pSrc
  @param    pConsumed     optional pointer to receive total bytes consumed (may be NULL)
  @return   BUNDLE_ERR_NONE on success, or a bundleErr_t error code
*///-----------------------------------------------------------------------------------------------
bundleErr_t FlyBundleDecode(flyBundle_t *pToBundle, const uint8_t *pSrc, size_t len,
                            size_t *pConsumed)
{
  size_t      pos = 0;
  size_t      blockStart;
  size_t      n = 0;
  size_t      count = 0;
  size_t      expectedCount;
  uint64_t    crcTypeU64 = 0;
  uint64_t    dtnTimeU64 = 0;
  bundleErr_t err;
  bool_t      fSawPayload = FALSE;
  uint64_t    aSeenNums[BUNDLE_MAX_TRACKED_BLKS];
  unsigned    seenCount = 0;

  if((pToBundle == NULL) || (pSrc == NULL))
    return BUNDLE_ERR_BAD_ARG;
  if(pConsumed != NULL)
    *pConsumed = 0;

  memset(pToBundle, 0, sizeof(*pToBundle));

  // Bundle must start with CBOR indefinite-length array (0x9f)
  if((len < 3) || (pSrc[0] != BUNDLE_CBOR_INDEF_ARRAY))
    return BUNDLE_ERR_NOT_CBOR;
  pos = 1;

  // --- Decode Primary Block (RFC 9171 section 4.3.1) ---
  blockStart = pos;
  if((FlyCborGetType(pSrc + pos, len - pos) != FLYCBOR_ARRAY) ||
     !FlyCborGetCount(pSrc + pos, len - pos, &count, &n) ||
     (count < 8) || (count > 11))
    return BUNDLE_ERR_NOT_CBOR;
  pos += n;

  // Version
  if(!FlyCborGetUint(pSrc + pos, len - pos, &pToBundle->version, &n))
    return BUNDLE_ERR_NOT_CBOR;
  pos += n;
  if(pToBundle->version != FLY_BUNDLE_VERSION)
    return BUNDLE_ERR_BAD_VERSION;

  // Bundle Processing Control Flags
  if(!FlyCborGetUint(pSrc + pos, len - pos, &pToBundle->flags, &n))
    return BUNDLE_ERR_NOT_CBOR;
  pos += n;

  // CRC Type
  if(!FlyCborGetUint(pSrc + pos, len - pos, &crcTypeU64, &n))
    return BUNDLE_ERR_NOT_CBOR;
  pos += n;
  if(!IsValidCrcType(crcTypeU64))
    return BUNDLE_ERR_BAD_CRC_TYPE;
  pToBundle->crcType = (bundleCrcType_t)crcTypeU64;

  // Verify array element count matches fragment + CRC flags
  expectedCount = 8;
  if(pToBundle->flags & BUNDLE_FLAG_IS_FRAGMENT)
    expectedCount += 2;
  if(pToBundle->crcType != BUNDLE_CRC_NONE)
    expectedCount += 1;
  if(count != expectedCount)
    return BUNDLE_ERR_NOT_CBOR;

  // Destination, Source, Report-To EIDs
  err = DecodeEid(&pToBundle->dst, pSrc + pos, len - pos, &n);
  if(err != BUNDLE_ERR_NONE)
    return err;
  pos += n;

  err = DecodeEid(&pToBundle->src, pSrc + pos, len - pos, &n);
  if(err != BUNDLE_ERR_NONE)
    return err;
  pos += n;

  err = DecodeEid(&pToBundle->reportTo, pSrc + pos, len - pos, &n);
  if(err != BUNDLE_ERR_NONE)
    return err;
  pos += n;

  // Validate bundle control flags against source EID and admin record rules
  err = ValidateBundleFlags(pToBundle->flags, &pToBundle->src);
  if(err != BUNDLE_ERR_NONE)
    return err;

  // Creation Timestamp: [dtnTime, seqNum]
  {
    size_t tsCount = 0;
    if((FlyCborGetType(pSrc + pos, len - pos) != FLYCBOR_ARRAY) ||
       !FlyCborGetCount(pSrc + pos, len - pos, &tsCount, &n) ||
       (tsCount != 2))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;

    if(!FlyCborGetUint(pSrc + pos, len - pos, &dtnTimeU64, &n))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;
    if(dtnTimeU64 > (uint64_t)INT64_MAX)
      return BUNDLE_ERR_NOT_CBOR;
    pToBundle->timestamp.dtnTime = (flydtntime_t)dtnTimeU64;

    if(!FlyCborGetUint(pSrc + pos, len - pos, &pToBundle->timestamp.seqNum, &n))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;
  }

  // Lifetime (ms)
  if(!FlyCborGetUint(pSrc + pos, len - pos, &pToBundle->lifetime, &n))
    return BUNDLE_ERR_NOT_CBOR;
  pos += n;

  // Fragmentation fields (if fragment)
  if(pToBundle->flags & BUNDLE_FLAG_IS_FRAGMENT)
  {
    if(!FlyCborGetUint(pSrc + pos, len - pos, &pToBundle->fragOffset, &n))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;
    if(!FlyCborGetUint(pSrc + pos, len - pos, &pToBundle->totalAppDataLen, &n))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;
  }

  // Primary Block CRC
  if(pToBundle->crcType != BUNDLE_CRC_NONE)
  {
    const uint8_t  *pCrcBytes = NULL;
    size_t          crcBytesLen = 0;
    if(!FlyCborGetBytes(pSrc + pos, len - pos, &pCrcBytes, &crcBytesLen, &n))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;

    err = VerifyBlockCrc(pSrc + blockStart, pos - blockStart,
                         pCrcBytes, crcBytesLen, pToBundle->crcType);
    if(err != BUNDLE_ERR_NONE)
      return err;
  }

  // --- Decode Canonical Blocks until CBOR break (0xff) ---
  while(pos < len)
  {
    uint64_t        blkType = 0;
    uint64_t        blkNum = 0;
    uint64_t        blkFlags = 0;
    uint64_t        blkCrcU64 = 0;
    bundleCrcType_t blkCrcType;
    const uint8_t  *pBlkData = NULL;
    size_t          blkDataLen = 0;

    if(pSrc[pos] == BUNDLE_CBOR_BREAK)
    {
      pos++;
      if(!fSawPayload)
        return BUNDLE_ERR_NO_PAYLOAD;
      if((pToBundle->timestamp.dtnTime == FLY_DTN_TIME_UNKNOWN) && !pToBundle->fHasBundleAge)
        return BUNDLE_ERR_BAD_BLOCK;
      if(pConsumed != NULL)
        *pConsumed = pos;
      return BUNDLE_ERR_NONE;
    }

    // Payload block must be the last block in the bundle (RFC 9171 section 4.1)
    if(fSawPayload)
      return BUNDLE_ERR_BAD_BLOCK;

    blockStart = pos;
    if((FlyCborGetType(pSrc + pos, len - pos) != FLYCBOR_ARRAY) ||
       !FlyCborGetCount(pSrc + pos, len - pos, &count, &n) ||
       ((count != 5) && (count != 6)))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;

    if(!FlyCborGetUint(pSrc + pos, len - pos, &blkType, &n))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;

    if(!FlyCborGetUint(pSrc + pos, len - pos, &blkNum, &n))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;

    if(!FlyCborGetUint(pSrc + pos, len - pos, &blkFlags, &n))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;

    if(!FlyCborGetUint(pSrc + pos, len - pos, &blkCrcU64, &n))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;
    if(!IsValidCrcType(blkCrcU64))
      return BUNDLE_ERR_BAD_CRC_TYPE;
    blkCrcType = (bundleCrcType_t)blkCrcU64;

    expectedCount = (blkCrcType == BUNDLE_CRC_NONE) ? 5 : 6;
    if(count != expectedCount)
      return BUNDLE_ERR_NOT_CBOR;

    // Block number 0 is reserved for the primary block; every canonical block number must be unique
    if((blkNum == 0) || BlockNumExists(aSeenNums, seenCount, blkNum))
      return BUNDLE_ERR_BAD_BLOCK;
    if(seenCount < BUNDLE_MAX_TRACKED_BLKS)
      aSeenNums[seenCount++] = blkNum;

    // Block-type-specific data (definite-length CBOR byte string per section 4.3.2 & Errata 8645)
    if(!FlyCborGetBytes(pSrc + pos, len - pos, &pBlkData, &blkDataLen, &n))
      return BUNDLE_ERR_NOT_CBOR;
    pos += n;

    // Canonical Block CRC
    if(blkCrcType != BUNDLE_CRC_NONE)
    {
      const uint8_t  *pCrcBytes = NULL;
      size_t          crcBytesLen = 0;
      if(!FlyCborGetBytes(pSrc + pos, len - pos, &pCrcBytes, &crcBytesLen, &n))
        return BUNDLE_ERR_NOT_CBOR;
      pos += n;

      err = VerifyBlockCrc(pSrc + blockStart, pos - blockStart,
                           pCrcBytes, crcBytesLen, blkCrcType);
      if(err != BUNDLE_ERR_NONE)
        return err;
    }

    // Dispatch by block type
    if(blkType == BUNDLE_BLK_PAYLOAD)
    {
      if(blkNum != 1)
        return BUNDLE_ERR_BAD_BLOCK;
      pToBundle->payloadFlags   = blkFlags;
      pToBundle->payloadCrcType = blkCrcType;
      pToBundle->pPayload       = pBlkData;
      pToBundle->payloadLen     = blkDataLen;
      fSawPayload = TRUE;
    }
    else if(blkType == BUNDLE_BLK_PREV_NODE)
    {
      size_t consumed = 0;
      if((blkNum == 1) || pToBundle->fHasPrevNode)
        return BUNDLE_ERR_BAD_BLOCK;
      err = DecodeEid(&pToBundle->prevNode, pBlkData, blkDataLen, &consumed);
      if((err != BUNDLE_ERR_NONE) || (consumed != blkDataLen))
        return (err != BUNDLE_ERR_NONE) ? err : BUNDLE_ERR_BAD_BLOCK;
      pToBundle->prevNodeFlags   = blkFlags;
      pToBundle->prevNodeCrcType = blkCrcType;
      pToBundle->fHasPrevNode    = TRUE;
    }
    else if(blkType == BUNDLE_BLK_BUNDLE_AGE)
    {
      size_t consumed = 0;
      if((blkNum == 1) || pToBundle->fHasBundleAge)
        return BUNDLE_ERR_BAD_BLOCK;
      if(!FlyCborGetUint(pBlkData, blkDataLen, &pToBundle->bundleAge, &consumed) ||
         (consumed != blkDataLen))
        return BUNDLE_ERR_BAD_BLOCK;
      pToBundle->bundleAgeFlags   = blkFlags;
      pToBundle->bundleAgeCrcType = blkCrcType;
      pToBundle->fHasBundleAge    = TRUE;
    }
    else if(blkType == BUNDLE_BLK_HOP_COUNT)
    {
      size_t    innerPos = 0;
      size_t    innerCount = 0;
      size_t    innerN = 0;
      uint64_t  hopLimit = 0;
      uint64_t  hopCount = 0;

      if((blkNum == 1) || pToBundle->fHasHopCount)
        return BUNDLE_ERR_BAD_BLOCK;
      if((FlyCborGetType(pBlkData, blkDataLen) != FLYCBOR_ARRAY) ||
         !FlyCborGetCount(pBlkData, blkDataLen, &innerCount, &innerN) ||
         (innerCount != 2))
        return BUNDLE_ERR_BAD_BLOCK;
      innerPos += innerN;

      if(!FlyCborGetUint(pBlkData + innerPos, blkDataLen - innerPos, &hopLimit, &innerN))
        return BUNDLE_ERR_BAD_BLOCK;
      innerPos += innerN;
      if((hopLimit < 1) || (hopLimit > 255))
        return BUNDLE_ERR_BAD_BLOCK;

      if(!FlyCborGetUint(pBlkData + innerPos, blkDataLen - innerPos, &hopCount, &innerN))
        return BUNDLE_ERR_BAD_BLOCK;
      innerPos += innerN;
      if(innerPos != blkDataLen)
        return BUNDLE_ERR_BAD_BLOCK;

      pToBundle->hopLimit        = hopLimit;
      pToBundle->hopCount        = hopCount;
      pToBundle->hopCountFlags   = blkFlags;
      pToBundle->hopCountCrcType = blkCrcType;
      pToBundle->fHasHopCount    = TRUE;
    }
    else
    {
      bundleBlock_t *pBlk;
      if(blkNum == 1)
        return BUNDLE_ERR_BAD_BLOCK;
      if(pToBundle->nExtBlocks >= FLY_BUNDLE_MAX_EXT_BLOCKS)
        return BUNDLE_ERR_TOO_MANY_BLOCKS;
      pBlk = &pToBundle->aExtBlocks[pToBundle->nExtBlocks++];
      pBlk->type    = blkType;
      pBlk->number  = blkNum;
      pBlk->flags   = blkFlags;
      pBlk->crcType = blkCrcType;
      pBlk->pData   = pBlkData;
      pBlk->dataLen = blkDataLen;
    }
  }

  // Reached end of buffer without CBOR break byte (0xff)
  return BUNDLE_ERR_NOT_CBOR;
}
