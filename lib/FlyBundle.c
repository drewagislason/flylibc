/**************************************************************************************************
  FlyBundle.c
  Copyright (c) 2026 Drew Gislason
  license: MIT <https://mit-license.org>
*///***********************************************************************************************
#include "FlyBundle.h"
#include "FlyDecode.h"

/*!
  @defgroup FlyAnsi   ANSI color, cursor position, and screen clearing API

  Features:

  1. Get size of screen
  2. Position cursor anywhere on screen
  3. Set current color for text, including background
  4. Colors are simple combination of foreground/background colors
*/

/*!
  @defgroup FlyBundle Encodes and decodes Bundles for a Delay-Tolerant Network.

  Bundles are created in CBOR. See Bundle Protocol 7: <https://www.rfc-editor.org/rfc/rfc9171.html>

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
