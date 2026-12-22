/**************************************************************************************************
  @file FlyBundle.h
  Copyright (c) 2026 Drew Gislason
  license: MIT <https://mit-license.org>
*///***********************************************************************************************
#ifndef FLY_BUNDLE_H
#define FLY_BUNDLE_H

#include "Fly.h"
#include "FlyDtnTime.h"

// allows source to be compiled with gcc or g++ compilers
#ifdef __cplusplus
  extern "C" {
#endif

// Bundle Protocol version supported (RFC 9171)
#define FLY_BUNDLE_VERSION          7

// Maximum length of a dtn: scheme-specific part string (including NUL terminator)
#ifndef FLY_BUNDLE_DTN_MAX
  #define FLY_BUNDLE_DTN_MAX        64
#endif

// Maximum number of non-standard extension blocks held in flyBundle_t
#ifndef FLY_BUNDLE_MAX_EXT_BLOCKS
  #define FLY_BUNDLE_MAX_EXT_BLOCKS 8
#endif

// Default bundle lifetime (24 hours in milliseconds)
#define FLY_BUNDLE_DEFAULT_LIFETIME 86400000ULL

// EID URI scheme code numbers (RFC 9171 section 4.2.5.1)
#define BUNDLE_SCHEME_DTN           1ULL
#define BUNDLE_SCHEME_IPN           2ULL

// Canonical block type codes (RFC 9171 sections 4.3.2, 4.4, 9.1)
#define BUNDLE_BLK_PAYLOAD          1ULL
#define BUNDLE_BLK_PREV_NODE        6ULL
#define BUNDLE_BLK_BUNDLE_AGE       7ULL
#define BUNDLE_BLK_HOP_COUNT        10ULL

// Bundle Processing Control Flags (RFC 9171 section 4.2.3)
#define BUNDLE_FLAG_IS_FRAGMENT         (1ULL << 0)   // 0x000001
#define BUNDLE_FLAG_ADMIN_RECORD        (1ULL << 1)   // 0x000002
#define BUNDLE_FLAG_DO_NOT_FRAGMENT     (1ULL << 2)   // 0x000004
#define BUNDLE_FLAG_APP_ACK_REQ         (1ULL << 5)   // 0x000020
#define BUNDLE_FLAG_STATUS_TIME_REQ     (1ULL << 6)   // 0x000040
#define BUNDLE_FLAG_REPORT_RECEPTION    (1ULL << 14)  // 0x004000
#define BUNDLE_FLAG_REPORT_FORWARDING   (1ULL << 16)  // 0x010000
#define BUNDLE_FLAG_REPORT_DELIVERY     (1ULL << 17)  // 0x020000
#define BUNDLE_FLAG_REPORT_DELETION     (1ULL << 18)  // 0x040000

// Block Processing Control Flags (RFC 9171 section 4.2.4)
#define BUNDLE_BLK_FLAG_REPLICATE       (1ULL << 0)   // 0x01
#define BUNDLE_BLK_FLAG_REPORT_ERR      (1ULL << 1)   // 0x02
#define BUNDLE_BLK_FLAG_DELETE_BUNDLE   (1ULL << 2)   // 0x04
#define BUNDLE_BLK_FLAG_DISCARD_BLOCK   (1ULL << 4)   // 0x10

// Error codes returned by FlyBundleEncode() and FlyBundleDecode()
typedef enum
{
  BUNDLE_ERR_NONE = 0,
  BUNDLE_ERR_BAD_ARG,
  BUNDLE_ERR_TOO_SMALL,
  BUNDLE_ERR_NOT_CBOR,
  BUNDLE_ERR_BAD_VERSION,
  BUNDLE_ERR_BAD_FLAGS,
  BUNDLE_ERR_BAD_CRC_TYPE,
  BUNDLE_ERR_BAD_CRC,
  BUNDLE_ERR_BAD_NET,
  BUNDLE_ERR_BAD_NODE,
  BUNDLE_ERR_BAD_BLOCK,
  BUNDLE_ERR_NO_PAYLOAD,
  BUNDLE_ERR_TOO_MANY_BLOCKS
} bundleErr_t;

// CRC type codes (RFC 9171 section 4.2.1)
typedef enum
{
  BUNDLE_CRC_NONE = 0,    // no CRC present
  BUNDLE_CRC_16   = 1,    // X.25 CRC-16 (2 bytes, big-endian)
  BUNDLE_CRC_32C  = 2     // Castagnoli CRC-32C (4 bytes, big-endian)
} bundleCrcType_t;

// Endpoint Identifier (EID), RFC 9171 section 4.2.5.1
// Supports dtn: (scheme 1, including dtn:none) and ipn: (scheme 2).
typedef struct
{
  uint64_t  scheme;                     // BUNDLE_SCHEME_DTN (1) or BUNDLE_SCHEME_IPN (2)
  bool_t    fNone;                      // TRUE for dtn:none (encoded as [1, 0])
  uint64_t  node;                       // ipn: node number
  uint64_t  service;                    // ipn: service number
  char      szSsp[FLY_BUNDLE_DTN_MAX];  // dtn: SSP string, e.g. "//node1/app"
} bundleEid_t;

// Creation timestamp (RFC 9171 section 4.2.7)
typedef struct
{
  flydtntime_t  dtnTime;  // ms since 2000-01-01 00:00:00 UTC (0 = unknown; requires Bundle Age)
  uint64_t      seqNum;   // sequence number within same dtnTime
} bundleTimestamp_t;

// Generic canonical extension block (RFC 9171 section 4.3.2)
typedef struct
{
  uint64_t        type;     // block type code (not 1/6/7/10 for generic extension blocks)
  uint64_t        number;   // unique block number (>= 2; payload is always 1)
  uint64_t        flags;    // BUNDLE_BLK_FLAG_*
  bundleCrcType_t crcType;  // BUNDLE_CRC_NONE, BUNDLE_CRC_16, or BUNDLE_CRC_32C
  const uint8_t  *pData;    // pointer to block-type-specific data bytes (zero-copy on decode)
  size_t          dataLen;  // length of pData in bytes
} bundleBlock_t;

// Complete RFC 9171 Bundle Protocol v7 bundle representation (no heap allocation required)
typedef struct
{
  // Primary block (RFC 9171 section 4.3.1)
  uint64_t          version;          // FLY_BUNDLE_VERSION (7)
  uint64_t          flags;            // BUNDLE_FLAG_*
  bundleCrcType_t   crcType;          // primary block CRC type
  bundleEid_t       dst;              // destination EID
  bundleEid_t       src;              // source node ID (may be dtn:none)
  bundleEid_t       reportTo;         // report-to EID (may be dtn:none)
  bundleTimestamp_t timestamp;        // creation timestamp [dtnTime, seqNum]
  uint64_t          lifetime;         // lifetime in milliseconds
  uint64_t          fragOffset;       // present iff BUNDLE_FLAG_IS_FRAGMENT is set
  uint64_t          totalAppDataLen;  // present iff BUNDLE_FLAG_IS_FRAGMENT is set

  // Standard RFC 9171 section 4.4 extension blocks (parsed/encoded automatically)
  bool_t            fHasPrevNode;     // block type 6: Previous Node
  bundleEid_t       prevNode;
  bundleCrcType_t   prevNodeCrcType;
  uint64_t          prevNodeFlags;

  bool_t            fHasBundleAge;    // block type 7: Bundle Age (required if dtnTime == 0)
  uint64_t          bundleAge;        // age in milliseconds
  bundleCrcType_t   bundleAgeCrcType;
  uint64_t          bundleAgeFlags;

  bool_t            fHasHopCount;     // block type 10: Hop Count
  uint64_t          hopLimit;         // 1..255
  uint64_t          hopCount;
  bundleCrcType_t   hopCountCrcType;
  uint64_t          hopCountFlags;

  // Additional / custom canonical extension blocks
  unsigned          nExtBlocks;
  bundleBlock_t     aExtBlocks[FLY_BUNDLE_MAX_EXT_BLOCKS];

  // Payload block (block type 1, block number 1, always last per RFC 9171 section 4.1)
  uint64_t          payloadFlags;     // BUNDLE_BLK_FLAG_*
  bundleCrcType_t   payloadCrcType;   // BUNDLE_CRC_NONE, BUNDLE_CRC_16, or BUNDLE_CRC_32C
  const uint8_t    *pPayload;         // pointer to payload bytes (zero-copy on decode)
  size_t            payloadLen;       // payload length in bytes
} flyBundle_t;

// Bundle initialization, encode, and decode
void          FlyBundleInit       (flyBundle_t *pBundle);
bundleErr_t   FlyBundleEncode     (uint8_t *pDst, size_t maxLen, size_t *pOutLen,
                                   const flyBundle_t *pFromBundle);
bundleErr_t   FlyBundleDecode     (flyBundle_t *pToBundle, const uint8_t *pSrc, size_t len,
                                   size_t *pConsumed);

// EID helpers
void          FlyBundleEidSetIpn  (bundleEid_t *pEid, uint64_t node, uint64_t service);
bool_t        FlyBundleEidSetDtn  (bundleEid_t *pEid, const char *szSsp);
void          FlyBundleEidSetNone (bundleEid_t *pEid);
bool_t        FlyBundleEidIsNone  (const bundleEid_t *pEid);

// CRC helpers (RFC 9171 section 4.2.1)
uint16_t      FlyBundleCrc16      (const uint8_t *pData, size_t len);
uint32_t      FlyBundleCrc32c     (const uint8_t *pData, size_t len);

// Error code to string
const char   *FlyBundleErrStr     (bundleErr_t err);

#ifdef __cplusplus
  }
#endif

#endif // FLY_BUNDLE_H
