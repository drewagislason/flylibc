/**************************************************************************************************
  FlyBundle.h
  Copyright (c) 2026 Drew Gislason
  license: MIT <https://mit-license.org>
*///***********************************************************************************************

#ifndef FLY_BUNDLE_H
#define FLY_BUNDLE_H
#include "Fly.h"

// allows source to be compiled with gcc or g++ compilers
#ifdef __cplusplus
  extern "C" {
#endif

typedef enum
{
  BUNDLE_ERR_NONE = 0,
  BUNDLE_ERR_BAD_NODE,
  BUNDLE_ERR_BAD_NET,
  BUNDLE_ERR_NOT_CBOR,
} bundleErr_t;

typedef struct
{
  char netName[4];    // e.g. ipn
  unsigned node;      // 
  unsigned service;   // 
} bundleNode_t;

typedef struct
{
  unsigned      flags;
  unsigned      crcType;
  bundleNode_t  dst;
  bundleNode_t  src;
  bundleNode_t  reportTo;
} flyBundle_t;

void FlyBundleInit(flyBundle_t *pBundle);
bundleErr_t FlyBundleEncode(const uint8_t *pToBytes, const flyBundle_t *pFromBundle);
bundleErr_t FlyBundleDecode(flyBundle_t *pToBundle, const uint8_t *pFromBytes);)

// allows source to be compiled with gcc or g++ compilers
#ifdef __cplusplus
  }
#endif

#endif // FLY_BUNDLE_H
