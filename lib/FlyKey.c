/**************************************************************************************************
  FlyKey.c - Full keyboard input, e.g. Alt-Left-Arrow, Ctrl-Space
  Copyright (c) 2024 Drew Gislason
  license: <https://mit-license.org>
**************************************************************************************************/
// cfmakeraw() is a BSD/glibc extension: make it visible even with -std=c99
#ifndef _DEFAULT_SOURCE
  #define _DEFAULT_SOURCE
#endif
#include <termios.h>
#include <stdio.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdint.h>
#include <string.h>
#include "FlyKey.h"
#include "FlySignal.h"

/*!
  @defgroup   FlyKey   Full keyboard input API with idle for other processing

  For terminal applications that need arrow keys, ctrl-keys, alt-keys, and fn keys.

  To get a full list of supported keys, see flylibc/examples/example_key.c

  Internally this uses the C standard library cfmakeraw(), tcsetattr() and read().
  See <https://linux.die.net/man/3/cfmakeraw>

  Features:

  1. Supports ctrl-, alt- and function keys
  2. Converts the key into a single keycode.
  3. Provdes names for keys, e.g. "Enter", "Ctrl-Left", "Fn10", etc...
  4. Allows idle processing for other computing (for example, TCP/IP)

  Tested on Linux and macOS.

  @example FlyKey: show name of each key until Esc exits

  ```c
  #include "FlyKey.h"

  int main(void)
  {
    flyKey_t  key = FLY_KEY_NONE;

    printf("Press any key, like ctrl-c, right-arrow, alt-q, etc... Press esc to exit.\n");
    while(key != FLY_KEY_ESC)
    {
      key = FlyKeyGetKey();
      printf("%s\n", FlyKeyName(key));
    }

    return 0;
  }
  ```

  For an example of an ANSI terminal editor using FlyKey, see <https://github.com/drewagislason/ned>
*/

/*************************************************************************
  Local types and defines
**************************************************************************/

typedef struct
{
  const uint8_t *pKeySeq;
  const char    *szName;
  uint8_t        len;
  flyKey_t       key;
} sFlyKeySeq_t;

typedef struct
{
  const char    *szName;
  flyKey_t       key;
} sFlyKeyNames_t;


static bool_t   FlyKeyInSequence            (flyKey_t *pKey);
static int      FlyKeyFindBytesInSeqArray   (int iLen, uint8_t *pKeySeq);
static int      FlyKeyIsFoundInSeqArray     (flyKey_t iKey);
static int      FlyKeyIsFoundInKeyNameArray (flyKey_t iKey);

// multi-byte key sequences (Mac OS X)
static const uint8_t mpFlyKeyBackTab[]        = { 27,91,90 };
static const uint8_t mpFlyKeyDelete[]         = { 27,91,51,126 };
static const uint8_t mpFlyKeyUp[]             = { 27,91,65 };
static const uint8_t mpFlyKeyDown[]           = { 27,91,66 };
static const uint8_t mpFlyKeyLeft[]           = { 27,91,68 };
static const uint8_t mpFlyKeyRight[]          = { 27,91,67 };
static const uint8_t mpFlyKeyHome[]           = { 27,79,72 };
static const uint8_t mpFlyKeyEnd[]            = { 27,79,70 };
static const uint8_t mpFlyKeyHome2[]          = { 27,91,49,126 };
static const uint8_t mpFlyKeyEnd2[]           = { 27,91,52,126 };
static const uint8_t mpFlyKeyPgUp[]           = { 27,91,53,126 };       // Esc[5~
static const uint8_t mpFlyKeyPgDn[]           = { 27,91,54,126 };       // Esc[6~
static const uint8_t mpFlyKeyCtrlUp[]         = { 27,91,49,59,53,65 };  // Esc[1;5A
static const uint8_t mpFlyKeyCtrlDown[]       = { 27,91,49,59,53,66 };  // Esc[1;5B
static const uint8_t mpFlyKeyCtrlLeft[]       = { 27,91,49,59,53,68 };
static const uint8_t mpFlyKeyCtrlRight[]      = { 27,91,49,59,53,67 };
static const uint8_t mpFlyKeyAltLeft[]        = { 27,98 };
static const uint8_t mpFlyKeyAltRight[]       = { 27,102 };
static const uint8_t mpFlyKeyShiftLeft[]      = { 27,91,49,59,50,68 }; 
static const uint8_t mpFlyKeyShiftRight[]     = { 27,91,49,59,50,67 };
static const uint8_t mpFlyKeyCtrlBackspace[]  = { 27,91,51,59,53,126 };
static const uint8_t mpFlyKeyFn1[]            = { 27,79,80 };
static const uint8_t mpFlyKeyFn2[]            = { 27,79,81 };
static const uint8_t mpFlyKeyFn3[]            = { 27,79,82 };
static const uint8_t mpFlyKeyFn4[]            = { 27,79,83 };
static const uint8_t mpFlyKeyFn5[]            = { 27,91,49,53,126 };
static const uint8_t mpFlyKeyFn1_Linux[]      = { 27,91,91,65 };
static const uint8_t mpFlyKeyFn2_Linux[]      = { 27,91,91,66 };
static const uint8_t mpFlyKeyFn3_Linux[]      = { 27,91,91,67 };
static const uint8_t mpFlyKeyFn4_Linux[]      = { 27,91,91,68 };
static const uint8_t mpFlyKeyFn5_Linux[]      = { 27,91,91,69 };
static const uint8_t mpFlyKeyFn6[]            = { 27,91,49,55,126 };
static const uint8_t mpFlyKeyFn7[]            = { 27,91,49,56,126 };
static const uint8_t mpFlyKeyFn8[]            = { 27,91,49,57,126 };
static const uint8_t mpFlyKeyFn9[]            = { 27,91,50,48,126 };
static const uint8_t mpFlyKeyFn10[]           = { 27,91,50,49,126 };
static const uint8_t mpFlyKeyFn11[]           = { 27,91,50,51,126 };
static const uint8_t mpFlyKeyFn12[]           = { 27,91,50,52,126 };
static const uint8_t mpFlyKeyEsc[]            = { 27,255 };
static const uint8_t mpFlyKeyEsc2[]           = { 27,27 };
static const uint8_t mpFlyKeyAltA[]           = { 195,165 };
static const uint8_t mpFlyKeyAltB[]           = { 226,136,171 };
static const uint8_t mpFlyKeyAltC[]           = { 195,167 };
static const uint8_t mpFlyKeyAltD[]           = { 226,136,130 };
static const uint8_t mpFlyKeyAltF[]           = { 198,146 };
static const uint8_t mpFlyKeyAltG[]           = { 194,169 };
static const uint8_t mpFlyKeyAltH[]           = { 203,153 };
static const uint8_t mpFlyKeyAltJ[]           = { 226,136,134 };
static const uint8_t mpFlyKeyAltK[]           = { 203,154 };
static const uint8_t mpFlyKeyAltL[]           = { 194,172 };
static const uint8_t mpFlyKeyAltM[]           = { 194,181 };
static const uint8_t mpFlyKeyAltO[]           = { 195,184 };
static const uint8_t mpFlyKeyAltP[]           = { 207,128 };
static const uint8_t mpFlyKeyAltQ[]           = { 197,147 };
static const uint8_t mpFlyKeyAltR[]           = { 194,174 };
static const uint8_t mpFlyKeyAltS[]           = { 195,159 };
static const uint8_t mpFlyKeyAltT[]           = { 226,128,160 };
static const uint8_t mpFlyKeyAltV[]           = { 226,136,154 };
static const uint8_t mpFlyKeyAltW[]           = { 226,136,145 };
static const uint8_t mpFlyKeyAltX[]           = { 226,137,136 };
static const uint8_t mpFlyKeyAltZ[]           = { 206,169 };
static const uint8_t mpFlyKeyAltA_2[]         = { 27,97 };
static const uint8_t mpFlyKeyAltB_2[]         = { 27,98 };
static const uint8_t mpFlyKeyAltC_2[]         = { 27,99 };
static const uint8_t mpFlyKeyAltD_2[]         = { 27,100 };
static const uint8_t mpFlyKeyAltE_2[]         = { 27,101 };
static const uint8_t mpFlyKeyAltF_2[]         = { 27,102 };
static const uint8_t mpFlyKeyAltG_2[]         = { 27,103 };
static const uint8_t mpFlyKeyAltH_2[]         = { 27,104 };
static const uint8_t mpFlyKeyAltI_2[]         = { 27,105 };
static const uint8_t mpFlyKeyAltJ_2[]         = { 27,106 };
static const uint8_t mpFlyKeyAltK_2[]         = { 27,107 };
static const uint8_t mpFlyKeyAltL_2[]         = { 27,108 };
static const uint8_t mpFlyKeyAltM_2[]         = { 27,109 };
static const uint8_t mpFlyKeyAltN_2[]         = { 27,110 };
static const uint8_t mpFlyKeyAltO_2[]         = { 27,111 };
static const uint8_t mpFlyKeyAltP_2[]         = { 27,112 };
static const uint8_t mpFlyKeyAltQ_2[]         = { 27,113 };
static const uint8_t mpFlyKeyAltR_2[]         = { 27,114 };
static const uint8_t mpFlyKeyAltS_2[]         = { 27,115 };
static const uint8_t mpFlyKeyAltT_2[]         = { 27,116 };
static const uint8_t mpFlyKeyAltU_2[]         = { 27,117 };
static const uint8_t mpFlyKeyAltV_2[]         = { 27,118 };
static const uint8_t mpFlyKeyAltW_2[]         = { 27,119 };
static const uint8_t mpFlyKeyAltX_2[]         = { 27,120 };
static const uint8_t mpFlyKeyAltY_2[]         = { 27,121 };
static const uint8_t mpFlyKeyAltZ_2[]         = { 27,122 };
static const uint8_t mpFlyKeyAltDash[]        = { 226,128,147 };
static const uint8_t mpFlyKeyAltEqual[]       = { 226,137,160 };
static const uint8_t mpFlyKeyAltLeftBrace[]   = { 226,128,156 };
static const uint8_t mpFlyKeyAltRightBrace[]  = { 226,128,152 };
static const uint8_t mpFlyKeyAltBackslash[]   = { 194,171 };
static const uint8_t mpFlyKeyAltSpace[]       = { 194, 160 };
static const uint8_t mpFlyKeyAltColon[]       = { 226,128,166 };
static const uint8_t mpFlyKeyAltQuote[]       = { 195,166 };
static const uint8_t mpFlyKeyAltComma[]       = { 226,137,164 };
static const uint8_t mpFlyKeyAltPeriod[]      = { 226,137,165 };
static const uint8_t mpFlyKeyAltSlash[]       = { 195,183 };
static const uint8_t mpFlyKeyAltShiftEqual[]  = { 0xc2, 0xb1 };        // U+00B1, Option-Shift-=
static const uint8_t mpFlyKeyAltShiftDash[]   = { 0xe2, 0x80, 0x94 };  // U+2014, Option-Shift--


static const sFlyKeySeq_t maFlyKeySequences[] =
{
  { mpFlyKeyUp, (const char *)"Up", sizeof(mpFlyKeyUp), FLY_KEY_UP },
  { mpFlyKeyDown, (const char *)"Down", sizeof(mpFlyKeyDown), FLY_KEY_DOWN },
  { mpFlyKeyLeft, (const char *)"Left", sizeof(mpFlyKeyDown), FLY_KEY_LEFT },
  { mpFlyKeyRight, (const char *)"Right", sizeof(mpFlyKeyDown), FLY_KEY_RIGHT },
  { mpFlyKeyHome, (const char *)"Home", sizeof(mpFlyKeyHome), FLY_KEY_HOME },
  { mpFlyKeyEnd, (const char *)"End", sizeof(mpFlyKeyEnd), FLY_KEY_END },
  { mpFlyKeyHome2, (const char *)"Home", sizeof(mpFlyKeyHome2), FLY_KEY_HOME },
  { mpFlyKeyEnd2, (const char *)"End", sizeof(mpFlyKeyEnd2), FLY_KEY_END },
  { mpFlyKeyPgUp, (const char *)"PgUp", sizeof(mpFlyKeyPgUp), FLY_KEY_PGUP },
  { mpFlyKeyPgDn, (const char *)"PgDn", sizeof(mpFlyKeyPgDn), FLY_KEY_PGDN },
  { mpFlyKeyCtrlUp,(const char *)"Ctrl-Up", sizeof(mpFlyKeyCtrlUp), FLY_KEY_CTRL_UP },
  { mpFlyKeyCtrlDown,(const char *)"Ctrl-Down", sizeof(mpFlyKeyCtrlDown), FLY_KEY_CTRL_DOWN },
  { mpFlyKeyCtrlLeft,(const char *)"Ctrl-Left", sizeof(mpFlyKeyCtrlLeft), FLY_KEY_CTRL_LEFT },
  { mpFlyKeyCtrlRight,(const char *)"Ctrl-Right", sizeof(mpFlyKeyCtrlRight), FLY_KEY_CTRL_RIGHT },
  { mpFlyKeyAltLeft,(const char *)"Alt-Left", sizeof(mpFlyKeyAltLeft), FLY_KEY_ALT_LEFT },
  { mpFlyKeyAltRight,(const char *)"Alt-Right", sizeof(mpFlyKeyAltRight), FLY_KEY_ALT_RIGHT },
  { mpFlyKeyShiftLeft,(const char *)"Shift-Left", sizeof(mpFlyKeyShiftLeft), FLY_KEY_SHIFT_LEFT },
  { mpFlyKeyShiftRight,(const char *)"Shift-Right", sizeof(mpFlyKeyShiftRight), FLY_KEY_SHIFT_RIGHT },
  { mpFlyKeyCtrlBackspace,(const char *)"Ctrl-Backspace", sizeof(mpFlyKeyCtrlBackspace), FLY_KEY_CTRL_BACKSPACE },
  { mpFlyKeyEsc,  (const char *)"Esc",   sizeof(mpFlyKeyEsc), FLY_KEY_ESC },
  { mpFlyKeyEsc2, (const char *)"Esc",   sizeof(mpFlyKeyEsc2), FLY_KEY_ESC },
  { mpFlyKeyBackTab, (const char *)"Backtab", sizeof(mpFlyKeyBackTab), FLY_KEY_BACK_TAB },
  { mpFlyKeyDelete, (const char *)"Delete", sizeof(mpFlyKeyDelete), FLY_KEY_DELETE },
  { mpFlyKeyAltDash, (const char *)"Alt--", sizeof(mpFlyKeyAltDash), FLY_KEY_ALT_DASH },
  { mpFlyKeyAltEqual, (const char *)"Alt-=", sizeof(mpFlyKeyAltEqual), FLY_KEY_ALT_EQUAL },
  { mpFlyKeyAltLeftBrace, (const char *)"Alt-[", sizeof(mpFlyKeyAltLeftBrace), FLY_KEY_ALT_LEFT_BRACE },
  { mpFlyKeyAltRightBrace, (const char *)"Alt-]", sizeof(mpFlyKeyAltLeftBrace), FLY_KEY_ALT_RIGHT_BRACE },
  { mpFlyKeyAltBackslash, (const char *)"Alt-\\", sizeof(mpFlyKeyAltBackslash), FLY_KEY_ALT_BACKSLASH },
  { mpFlyKeyAltSpace, (const char *)"Alt-Space", sizeof(mpFlyKeyAltSpace), FLY_KEY_ALT_SPACE },
  { mpFlyKeyAltColon, (const char *)"Alt-;", sizeof(mpFlyKeyAltColon), FLY_KEY_ALT_COLON },
  { mpFlyKeyAltQuote, (const char *)"Alt-'", sizeof(mpFlyKeyAltQuote), FLY_KEY_ALT_QUOTE },
  { mpFlyKeyAltComma, (const char *)"Alt-,", sizeof(mpFlyKeyAltComma), FLY_KEY_ALT_COMMA },
  { mpFlyKeyAltPeriod, (const char *)"Alt-.", sizeof(mpFlyKeyAltPeriod), FLY_KEY_ALT_PERIOD },
  { mpFlyKeyAltSlash, (const char *)"Alt-/", sizeof(mpFlyKeyAltSlash), FLY_KEY_ALT_SLASH },
  { mpFlyKeyAltShiftEqual, (const char *)"Alt-Shift-=", sizeof(mpFlyKeyAltShiftEqual), FLY_KEY_ALT_SHIFT_EQUAL },
  { mpFlyKeyAltShiftDash, (const char *)"Alt-Shift--", sizeof(mpFlyKeyAltShiftDash), FLY_KEY_ALT_SHIFT_DASH },
  { mpFlyKeyFn1, (const char *)"Fn1", sizeof(mpFlyKeyFn1), FLY_KEY_FN1 },
  { mpFlyKeyFn2, (const char *)"Fn2", sizeof(mpFlyKeyFn2), FLY_KEY_FN2 },
  { mpFlyKeyFn3, (const char *)"Fn3", sizeof(mpFlyKeyFn3), FLY_KEY_FN3 },
  { mpFlyKeyFn4, (const char *)"Fn4", sizeof(mpFlyKeyFn4), FLY_KEY_FN4 },
  { mpFlyKeyFn5, (const char *)"Fn5", sizeof(mpFlyKeyFn5), FLY_KEY_FN5 },
  { mpFlyKeyFn1_Linux, (const char *)"Fn1", sizeof(mpFlyKeyFn1_Linux), FLY_KEY_FN1 },
  { mpFlyKeyFn2_Linux, (const char *)"Fn2", sizeof(mpFlyKeyFn2_Linux), FLY_KEY_FN2 },
  { mpFlyKeyFn3_Linux, (const char *)"Fn3", sizeof(mpFlyKeyFn3_Linux), FLY_KEY_FN3 },
  { mpFlyKeyFn4_Linux, (const char *)"Fn4", sizeof(mpFlyKeyFn4_Linux), FLY_KEY_FN4 },
  { mpFlyKeyFn5_Linux, (const char *)"Fn5", sizeof(mpFlyKeyFn5_Linux), FLY_KEY_FN5 },
  { mpFlyKeyFn6, (const char *)"Fn6", sizeof(mpFlyKeyFn6), FLY_KEY_FN6 },
  { mpFlyKeyFn7, (const char *)"Fn7", sizeof(mpFlyKeyFn7), FLY_KEY_FN7 },
  { mpFlyKeyFn8, (const char *)"Fn8", sizeof(mpFlyKeyFn8), FLY_KEY_FN8 },
  { mpFlyKeyFn9, (const char *)"Fn9", sizeof(mpFlyKeyFn9), FLY_KEY_FN9 },
  { mpFlyKeyFn10, (const char *)"Fn10", sizeof(mpFlyKeyFn10), FLY_KEY_FN10 },
  { mpFlyKeyFn11, (const char *)"Fn11", sizeof(mpFlyKeyFn11), FLY_KEY_FN11 },
  { mpFlyKeyFn12, (const char *)"Fn12", sizeof(mpFlyKeyFn12), FLY_KEY_FN12 },
  { mpFlyKeyAltA, (const char *)"Alt-A", sizeof(mpFlyKeyAltA), FLY_KEY_ALT_A },
  { mpFlyKeyAltB, (const char *)"Alt-B", sizeof(mpFlyKeyAltB), FLY_KEY_ALT_B },
  { mpFlyKeyAltC, (const char *)"Alt-C", sizeof(mpFlyKeyAltC), FLY_KEY_ALT_C },
  { mpFlyKeyAltD, (const char *)"Alt-D", sizeof(mpFlyKeyAltD), FLY_KEY_ALT_D },
  { mpFlyKeyAltF, (const char *)"Alt-F", sizeof(mpFlyKeyAltF), FLY_KEY_ALT_F },
  { mpFlyKeyAltG, (const char *)"Alt-G", sizeof(mpFlyKeyAltG), FLY_KEY_ALT_G },
  { mpFlyKeyAltH, (const char *)"Alt-H", sizeof(mpFlyKeyAltH), FLY_KEY_ALT_H },
  { mpFlyKeyAltJ, (const char *)"Alt-J", sizeof(mpFlyKeyAltJ), FLY_KEY_ALT_J },
  { mpFlyKeyAltK, (const char *)"Alt-K", sizeof(mpFlyKeyAltK), FLY_KEY_ALT_K },
  { mpFlyKeyAltL, (const char *)"Alt-L", sizeof(mpFlyKeyAltL), FLY_KEY_ALT_L },
  { mpFlyKeyAltM, (const char *)"Alt-M", sizeof(mpFlyKeyAltM), FLY_KEY_ALT_M },
  { mpFlyKeyAltO, (const char *)"Alt-O", sizeof(mpFlyKeyAltO), FLY_KEY_ALT_O },
  { mpFlyKeyAltP, (const char *)"Alt-P", sizeof(mpFlyKeyAltP), FLY_KEY_ALT_P },
  { mpFlyKeyAltQ, (const char *)"Alt-Q", sizeof(mpFlyKeyAltQ), FLY_KEY_ALT_Q },
  { mpFlyKeyAltR, (const char *)"Alt-R", sizeof(mpFlyKeyAltR), FLY_KEY_ALT_R },
  { mpFlyKeyAltS, (const char *)"Alt-S", sizeof(mpFlyKeyAltS), FLY_KEY_ALT_S },
  { mpFlyKeyAltT, (const char *)"Alt-T", sizeof(mpFlyKeyAltT), FLY_KEY_ALT_T },
  { mpFlyKeyAltV, (const char *)"Alt-V", sizeof(mpFlyKeyAltV), FLY_KEY_ALT_V },
  { mpFlyKeyAltW, (const char *)"Alt-W", sizeof(mpFlyKeyAltW), FLY_KEY_ALT_W },
  { mpFlyKeyAltX, (const char *)"Alt-X", sizeof(mpFlyKeyAltX), FLY_KEY_ALT_X },
  { mpFlyKeyAltZ, (const char *)"Alt-Z", sizeof(mpFlyKeyAltZ), FLY_KEY_ALT_Z },
  { mpFlyKeyAltA_2, (const char *)"Alt-A", sizeof(mpFlyKeyAltA_2), FLY_KEY_ALT_A },
  { mpFlyKeyAltB_2, (const char *)"Alt-B", sizeof(mpFlyKeyAltB_2), FLY_KEY_ALT_B },
  { mpFlyKeyAltC_2, (const char *)"Alt-C", sizeof(mpFlyKeyAltC_2), FLY_KEY_ALT_C },
  { mpFlyKeyAltD_2, (const char *)"Alt-D", sizeof(mpFlyKeyAltD_2), FLY_KEY_ALT_D },
  { mpFlyKeyAltE_2, (const char *)"Alt-E", sizeof(mpFlyKeyAltE_2), FLY_KEY_ALT_E },
  { mpFlyKeyAltF_2, (const char *)"Alt-F", sizeof(mpFlyKeyAltF_2), FLY_KEY_ALT_F },
  { mpFlyKeyAltG_2, (const char *)"Alt-G", sizeof(mpFlyKeyAltG_2), FLY_KEY_ALT_G },
  { mpFlyKeyAltH_2, (const char *)"Alt-H", sizeof(mpFlyKeyAltH_2), FLY_KEY_ALT_H },
  { mpFlyKeyAltI_2, (const char *)"Alt-I", sizeof(mpFlyKeyAltI_2), FLY_KEY_ALT_I },
  { mpFlyKeyAltJ_2, (const char *)"Alt-J", sizeof(mpFlyKeyAltJ_2), FLY_KEY_ALT_J },
  { mpFlyKeyAltK_2, (const char *)"Alt-K", sizeof(mpFlyKeyAltK_2), FLY_KEY_ALT_K },
  { mpFlyKeyAltL_2, (const char *)"Alt-L", sizeof(mpFlyKeyAltL_2), FLY_KEY_ALT_L },
  { mpFlyKeyAltM_2, (const char *)"Alt-M", sizeof(mpFlyKeyAltM_2), FLY_KEY_ALT_M },
  { mpFlyKeyAltN_2, (const char *)"Alt-N", sizeof(mpFlyKeyAltN_2), FLY_KEY_ALT_N },
  { mpFlyKeyAltO_2, (const char *)"Alt-O", sizeof(mpFlyKeyAltO_2), FLY_KEY_ALT_O },
  { mpFlyKeyAltP_2, (const char *)"Alt-P", sizeof(mpFlyKeyAltP_2), FLY_KEY_ALT_P },
  { mpFlyKeyAltQ_2, (const char *)"Alt-Q", sizeof(mpFlyKeyAltQ_2), FLY_KEY_ALT_Q },
  { mpFlyKeyAltR_2, (const char *)"Alt-R", sizeof(mpFlyKeyAltR_2), FLY_KEY_ALT_R },
  { mpFlyKeyAltS_2, (const char *)"Alt-S", sizeof(mpFlyKeyAltS_2), FLY_KEY_ALT_S },
  { mpFlyKeyAltT_2, (const char *)"Alt-T", sizeof(mpFlyKeyAltT_2), FLY_KEY_ALT_T },
  { mpFlyKeyAltU_2, (const char *)"Alt-U", sizeof(mpFlyKeyAltU_2), FLY_KEY_ALT_U },
  { mpFlyKeyAltV_2, (const char *)"Alt-V", sizeof(mpFlyKeyAltV_2), FLY_KEY_ALT_V },
  { mpFlyKeyAltW_2, (const char *)"Alt-W", sizeof(mpFlyKeyAltW_2), FLY_KEY_ALT_W },
  { mpFlyKeyAltX_2, (const char *)"Alt-X", sizeof(mpFlyKeyAltX_2), FLY_KEY_ALT_X },
  { mpFlyKeyAltY_2, (const char *)"Alt-Y", sizeof(mpFlyKeyAltY_2), FLY_KEY_ALT_Y },
  { mpFlyKeyAltZ_2, (const char *)"Alt-Z", sizeof(mpFlyKeyAltZ_2), FLY_KEY_ALT_Z }
};

// special keynames checked first (e.g. "Enter" instead of "Ctrl-M")
static const sFlyKeyNames_t maFlyKeyNames[] =
{
  { (const char *)"Ctrl-Space", FLY_KEY_CTRL_SPACE },
  { (const char *)"Esc",        FLY_KEY_ESC },
  { (const char *)"Tab",        FLY_KEY_TAB },
  { (const char *)"Enter",      FLY_KEY_ENTER },
  { (const char *)"Ctrl-\\",    FLY_KEY_CTRL_BACKSLASH },
  { (const char *)"Ctrl-]",     FLY_KEY_CTRL_RIGHT_BRACE },
  { (const char *)"Ctrl-^",     FLY_KEY_CTRL_CAROT },
  { (const char *)"Ctrl--",     FLY_KEY_CTRL_MINUS },
  { (const char *)"Backspace",  FLY_KEY_BACKSPACE },
  { (const char *)"Space",      (flyKey_t)' ' },
  { (const char *)"Ctrl-Home",  FLY_KEY_CTRL_HOME },
  { (const char *)"Ctrl-End",   FLY_KEY_CTRL_END },
  { (const char *)"Ctrl-PgUp",  FLY_KEY_CTRL_PGUP },
  { (const char *)"Ctrl-PgDn",  FLY_KEY_CTRL_PGDN },
  { (const char *)"Alt-Up",     FLY_KEY_ALT_UP },
  { (const char *)"Alt-Down",   FLY_KEY_ALT_DOWN },
  { (const char *)"Alt-Home",   FLY_KEY_ALT_HOME },
  { (const char *)"Alt-End",    FLY_KEY_ALT_END },
  { (const char *)"Alt-PgUp",   FLY_KEY_ALT_PGUP },
  { (const char *)"Alt-PgDn",   FLY_KEY_ALT_PGDN },
  { (const char *)"Shift-Up",         FLY_KEY_SHIFT_UP },
  { (const char *)"Shift-Down",       FLY_KEY_SHIFT_DOWN },
  { (const char *)"Shift-Home",       FLY_KEY_SHIFT_HOME },
  { (const char *)"Shift-End",        FLY_KEY_SHIFT_END },
  { (const char *)"Shift-PgUp",       FLY_KEY_SHIFT_PGUP },
  { (const char *)"Shift-PgDn",       FLY_KEY_SHIFT_PGDN },
  { (const char *)"Ctrl-Shift-Up",    FLY_KEY_CTRL_SHIFT_UP },
  { (const char *)"Ctrl-Shift-Down",  FLY_KEY_CTRL_SHIFT_DOWN },
  { (const char *)"Ctrl-Shift-Left",  FLY_KEY_CTRL_SHIFT_LEFT },
  { (const char *)"Ctrl-Shift-Right", FLY_KEY_CTRL_SHIFT_RIGHT },
  { (const char *)"Ctrl-Shift-Home",  FLY_KEY_CTRL_SHIFT_HOME },
  { (const char *)"Ctrl-Shift-End",   FLY_KEY_CTRL_SHIFT_END },
  { (const char *)"Alt-Shift-Up",     FLY_KEY_ALT_SHIFT_UP },
  { (const char *)"Alt-Shift-Down",   FLY_KEY_ALT_SHIFT_DOWN },
  { (const char *)"Alt-Shift-Left",   FLY_KEY_ALT_SHIFT_LEFT },
  { (const char *)"Alt-Shift-Right",  FLY_KEY_ALT_SHIFT_RIGHT },
  { (const char *)"Insert",           FLY_KEY_INSERT },
  { (const char *)"PasteBegin",       FLY_KEY_PASTE_BEGIN },
  { (const char *)"PasteEnd",         FLY_KEY_PASTE_END },
  { (const char *)"Shift-Enter",      FLY_KEY_SHIFT_ENTER },
  { (const char *)"Alt-E",      FLY_KEY_ALT_E },
  { (const char *)"Alt-I",      FLY_KEY_ALT_I },
  { (const char *)"Alt-N",      FLY_KEY_ALT_N },
  { (const char *)"Alt-U",      FLY_KEY_ALT_U },
  { (const char *)"Alt-Y",      FLY_KEY_ALT_Y },
  { (const char *)"None",       FLY_KEY_NONE }
};

/*************************************************************************************************
  Generic Esc sequence decoder (ECMA-48 CSI / SS3 grammar + xterm modifier parameter).

  Anything starting with Esc is parsed as ESC [ [private] params(;) [intermediate] final, or
  ESC O [params] final, instead of being matched against a table of whole strings. The xterm
  modifier parameter (1 + Shift:1 + Alt:2 + Ctrl:4 + Meta:8) is decoded, so every Shift/Ctrl/Alt
  combination of cursor, editing and function keys works on xterm, VTE, iTerm2, Terminal.app,
  Windows Terminal (WSL), tmux, Linux console and rxvt. Unknown sequences are swallowed whole
  instead of leaking their trailing bytes as typed text. Also understands kitty (CSI u), xterm
  modifyOtherKeys (CSI 27;m;c~) and bracketed paste (CSI 200~ / 201~). No allocation, no I/O.
**************************************************************************************************/
#define FKD_TIMEOUT       (-1)    // feed this when the Esc timeout expires with no byte
#define FKD_MAX_PARAMS    4
#define FKD_MAX_OUT       8       // aKeys[] passed to FlyKeyDecFeed() should hold this many

// xterm modifier bits (CSI 1;<1+mods>X)
#define FKD_MOD_SHIFT     0x01
#define FKD_MOD_ALT       0x02
#define FKD_MOD_CTRL      0x04
#define FKD_MOD_META      0x08    // folded into Alt

typedef struct
{
  uint8_t   state;
  uint8_t   fAlt;                 // Esc Esc [ ... (Alt prefix used by rxvt/Terminal.app)
  uint8_t   nParams;
  uint8_t   fSubParam;            // inside a ':' sub-parameter (kitty), ignore digits
  uint8_t   fOverflow;            // more than FKD_MAX_PARAMS params, ignore the rest
  uint8_t   nBytes;               // bytes seen after ESC [ or ESC O (0 = none yet)
  uint8_t   priv;                 // '<' '=' '>' '?' private marker, or 0
  uint8_t   inter;                // intermediate byte 0x20-0x2F, or 0
  uint8_t   fInPaste;             // between ESC[200~ and ESC[201~
  uint8_t   pasteMatch;           // bytes of ESC[201~ matched while in paste
  uint8_t   fEscBfWord;           // map Esc b / Esc f to Alt-Left / Alt-Right (Terminal.app)
  uint16_t  aParam[FKD_MAX_PARAMS];
} sFlyKeyDec_t;


typedef enum
{
  FKD_IDLE = 0,
  FKD_ESC,      // got ESC
  FKD_CSI,      // got ESC [
  FKD_SS3,      // got ESC O
  FKD_LINUX     // got ESC [ [  (Linux console F1-F5)
} flyKeyDecState_t;

// base keys (before modifiers)
typedef enum
{
  FKB_UP = 0, FKB_DOWN, FKB_LEFT, FKB_RIGHT, FKB_HOME, FKB_END, FKB_PGUP, FKB_PGDN,
  FKB_INSERT, FKB_DELETE, FKB_BACKTAB,
  FKB_F1, FKB_F2, FKB_F3, FKB_F4, FKB_F5, FKB_F6, FKB_F7, FKB_F8, FKB_F9, FKB_F10, FKB_F11, FKB_F12,
  FKB_COUNT
} flyKeyDecBase_t;

#define N FLY_KEY_NONE
// columns: plain, Shift, Ctrl, Ctrl-Shift, Alt, Alt-Shift
static const flyKey_t maModMap[FKB_COUNT][6] =
{
  { FLY_KEY_UP,     FLY_KEY_SHIFT_UP,    FLY_KEY_CTRL_UP,       FLY_KEY_CTRL_SHIFT_UP,    FLY_KEY_ALT_UP,    FLY_KEY_ALT_SHIFT_UP    },
  { FLY_KEY_DOWN,   FLY_KEY_SHIFT_DOWN,  FLY_KEY_CTRL_DOWN,     FLY_KEY_CTRL_SHIFT_DOWN,  FLY_KEY_ALT_DOWN,  FLY_KEY_ALT_SHIFT_DOWN  },
  { FLY_KEY_LEFT,   FLY_KEY_SHIFT_LEFT,  FLY_KEY_CTRL_LEFT,     FLY_KEY_CTRL_SHIFT_LEFT,  FLY_KEY_ALT_LEFT,  FLY_KEY_ALT_SHIFT_LEFT  },
  { FLY_KEY_RIGHT,  FLY_KEY_SHIFT_RIGHT, FLY_KEY_CTRL_RIGHT,    FLY_KEY_CTRL_SHIFT_RIGHT, FLY_KEY_ALT_RIGHT, FLY_KEY_ALT_SHIFT_RIGHT },
  { FLY_KEY_HOME,   FLY_KEY_SHIFT_HOME,  FLY_KEY_CTRL_HOME,     FLY_KEY_CTRL_SHIFT_HOME,  FLY_KEY_ALT_HOME,  N },
  { FLY_KEY_END,    FLY_KEY_SHIFT_END,   FLY_KEY_CTRL_END,      FLY_KEY_CTRL_SHIFT_END,   FLY_KEY_ALT_END,   N },
  { FLY_KEY_PGUP,   FLY_KEY_SHIFT_PGUP,  FLY_KEY_CTRL_PGUP,     N,                       FLY_KEY_ALT_PGUP,  N },
  { FLY_KEY_PGDN,   FLY_KEY_SHIFT_PGDN,  FLY_KEY_CTRL_PGDN,     N,                       FLY_KEY_ALT_PGDN,  N },
  { FLY_KEY_INSERT, N,                  N,                    N,                       N,                N },
  { FLY_KEY_DELETE, N,                  FLY_KEY_CTRL_BACKSPACE,N,                       N,                N },  // ESC[3;5~ was FlyKey's Ctrl-Backspace
  { FLY_KEY_BACK_TAB, N, N, N, N, N },
  { FLY_KEY_FN1, N, N, N, N, N }, { FLY_KEY_FN2, N, N, N, N, N }, { FLY_KEY_FN3,  N, N, N, N, N },
  { FLY_KEY_FN4, N, N, N, N, N }, { FLY_KEY_FN5, N, N, N, N, N }, { FLY_KEY_FN6,  N, N, N, N, N },
  { FLY_KEY_FN7, N, N, N, N, N }, { FLY_KEY_FN8, N, N, N, N, N }, { FLY_KEY_FN9,  N, N, N, N, N },
  { FLY_KEY_FN10,N, N, N, N, N }, { FLY_KEY_FN11,N, N, N, N, N }, { FLY_KEY_FN12, N, N, N, N, N }
};
#undef N

static const uint8_t mPasteEnd[6] = { 27, '[', '2', '0', '1', '~' };

/*-------------------------------------------------------------------------------------------------
  Convert the xterm modifier parameter (1 + bits) to FKD_MOD_SHIFT/ALT/CTRL. Meta (8, xterm) and
  kitty's super(8)/meta(32) are folded into Alt; Caps/Num Lock (64/128) and hyper(16) are ignored.
-------------------------------------------------------------------------------------------------*/
static unsigned FlyKeyDecDecodeMods(unsigned param)
{
  unsigned bits = (param > 1) ? (param - 1) : 0;
  unsigned mods = bits & (FKD_MOD_SHIFT | FKD_MOD_ALT | FKD_MOD_CTRL);
  if(bits & (0x08 | 0x20))
    mods |= FKD_MOD_ALT;
  return mods;
}

/*-------------------------------------------------------------------------------------------------
  Map base key + modifiers to a key. If FlyKey has no code for the exact combination, drop Alt,
  then Ctrl, then Shift until one exists (e.g. Ctrl-Alt-Up -> Ctrl-Up, Shift-F5 -> F5).
-------------------------------------------------------------------------------------------------*/
static flyKey_t FlyKeyDecMapBase(unsigned base, unsigned mods)
{
  static const uint8_t aCol[8] = { 0, 1, 4, 5, 2, 3, 2, 3 };  // index: shift|alt<<1|ctrl<<2
  flyKey_t key;

  if(base >= FKB_COUNT)
    return FLY_KEY_NONE;
  for(;;)
  {
    unsigned idx = (mods & FKD_MOD_SHIFT ? 1u : 0u) | (mods & FKD_MOD_ALT ? 2u : 0u) |
                   (mods & FKD_MOD_CTRL ? 4u : 0u);
    // Ctrl+Alt(+Shift) has no column: treat as Ctrl(+Shift) by dropping Alt below
    if((mods & FKD_MOD_ALT) && (mods & FKD_MOD_CTRL))
      key = FLY_KEY_NONE;
    else
      key = maModMap[base][aCol[idx]];
    if(key != FLY_KEY_NONE || mods == 0)
      return key;
    if(mods & FKD_MOD_ALT)        mods &= ~(unsigned)FKD_MOD_ALT;
    else if(mods & FKD_MOD_CTRL)  mods &= ~(unsigned)FKD_MOD_CTRL;
    else                          mods = 0;
  }
}

/*-------------------------------------------------------------------------------------------------
  Alt + printable ASCII (from ESC x, CSI u or CSI 27;m;c~) -> ned Alt key. Falls back to the
  plain character when FlyKey has no Alt code for it.
-------------------------------------------------------------------------------------------------*/
static flyKey_t FlyKeyDecAltChar(const sFlyKeyDec_t *pFlyKeyDec, unsigned c)
{
  if(c >= 'A' && c <= 'Z')
    c = c - 'A' + 'a';
  if(pFlyKeyDec->fEscBfWord && c == 'b')
    return FLY_KEY_ALT_LEFT;
  if(pFlyKeyDec->fEscBfWord && c == 'f')
    return FLY_KEY_ALT_RIGHT;
  if(c >= 'a' && c <= 'z')
    return (flyKey_t)(FLY_KEY_ALT_A + (c - 'a'));
  switch(c)
  {
    case '-':   return FLY_KEY_ALT_DASH;
    case '=':   return FLY_KEY_ALT_EQUAL;
    case '+':   return FLY_KEY_ALT_SHIFT_EQUAL;   // Shift-Alt-= (Esc +)
    case '_':   return FLY_KEY_ALT_SHIFT_DASH;    // Shift-Alt-- (Esc _)
    case '[':   return FLY_KEY_ALT_LEFT_BRACE;
    case ']':   return FLY_KEY_ALT_RIGHT_BRACE;
    case '\\':  return FLY_KEY_ALT_BACKSLASH;
    case ' ':   return FLY_KEY_ALT_SPACE;
    case ';':
    case ':':   return FLY_KEY_ALT_COLON;
    case '\'':  return FLY_KEY_ALT_QUOTE;
    case ',':   return FLY_KEY_ALT_COMMA;
    case '.':   return FLY_KEY_ALT_PERIOD;
    case '/':   return FLY_KEY_ALT_SLASH;
    case 127:   return FLY_KEY_BACKSPACE;
    default:    break;
  }
  if(c < 256)
    return (flyKey_t)c;   // Alt + other key: just the key
  return FLY_KEY_NONE;
}

/*-------------------------------------------------------------------------------------------------
  Map a Unicode code point plus modifiers, as sent by the kitty protocol (CSI cp;mods u) or xterm
  modifyOtherKeys (CSI 27;mods;cp ~), to a key.
*///-----------------------------------------------------------------------------------------------
static flyKey_t FlyKeyDecMapChar(unsigned cp, unsigned mods)
{
  sFlyKeyDec_t   dummy;
  dummy.fEscBfWord = 0;

  switch(cp)
  {
    case 27:  return FLY_KEY_ESC;
    case 13:  return (mods & FKD_MOD_SHIFT) ? FLY_KEY_SHIFT_ENTER : FLY_KEY_ENTER;
    case 9:   return (mods & FKD_MOD_SHIFT) ? FLY_KEY_BACK_TAB : FLY_KEY_TAB;
    case 8:
    case 127: return (mods & FKD_MOD_CTRL) ? FLY_KEY_CTRL_BACKSPACE : FLY_KEY_BACKSPACE;
    default:  break;
  }
  if(mods & FKD_MOD_CTRL)
  {
    if(cp >= 'a' && cp <= 'z') return (flyKey_t)(FLY_KEY_CTRL_A + (cp - 'a'));
    if(cp >= 'A' && cp <= 'Z') return (flyKey_t)(FLY_KEY_CTRL_A + (cp - 'A'));
    switch(cp)
    {
      case ' ': case '@': case '2':   return FLY_KEY_CTRL_SPACE;
      case '[':                       return FLY_KEY_ESC;
      case '\\':                      return FLY_KEY_CTRL_BACKSLASH;
      case ']':                       return FLY_KEY_CTRL_RIGHT_BRACE;
      case '^': case '6':             return FLY_KEY_CTRL_CAROT;
      case '-': case '_':             return FLY_KEY_CTRL_MINUS;
      default:                        break;
    }
  }
  if(mods & FKD_MOD_ALT)
    return FlyKeyDecAltChar(&dummy, cp);
  if((mods & FKD_MOD_SHIFT) && cp >= 'a' && cp <= 'z')
    cp = cp - 'a' + 'A';
  if(cp >= ' ' && cp <= '~')
    return (flyKey_t)cp;
  return FLY_KEY_NONE;   // non-ASCII code points have no 8-bit key
}

static void FlyKeyDecEmit(flyKey_t key, flyKey_t *aKeys, unsigned maxKeys, unsigned *pN)
{
  if(key != FLY_KEY_NONE && *pN < maxKeys)
    aKeys[(*pN)++] = key;
}

static void FlyKeyDecStartSeq(sFlyKeyDec_t *pFlyKeyDec, uint8_t state)
{
  unsigned i;
  pFlyKeyDec->state     = state;
  pFlyKeyDec->nParams   = 1;
  pFlyKeyDec->fSubParam = 0;
  pFlyKeyDec->fOverflow = 0;
  pFlyKeyDec->nBytes    = 0;
  pFlyKeyDec->priv      = 0;
  pFlyKeyDec->inter     = 0;
  for(i = 0; i < FKD_MAX_PARAMS; ++i)
    pFlyKeyDec->aParam[i] = 0;
}

// collect a parameter byte (0-9 ; :). Returns 1 if consumed.
static int FlyKeyDecParamByte(sFlyKeyDec_t *pFlyKeyDec, int byte)
{
  if(byte >= '0' && byte <= '9')
  {
    if(!pFlyKeyDec->fSubParam && !pFlyKeyDec->fOverflow)
    {
      uint16_t *p = &pFlyKeyDec->aParam[pFlyKeyDec->nParams - 1];
      unsigned  v = (unsigned)*p * 10u + (unsigned)(byte - '0');
      *p = (uint16_t)(v > 65535u ? 65535u : v);
    }
    return 1;
  }
  if(byte == ';')
  {
    pFlyKeyDec->fSubParam = 0;
    if(pFlyKeyDec->nParams < FKD_MAX_PARAMS)
      pFlyKeyDec->aParam[pFlyKeyDec->nParams++] = 0;
    else
      pFlyKeyDec->fOverflow = 1;
    return 1;
  }
  if(byte == ':')
  {
    pFlyKeyDec->fSubParam = 1;    // kitty sub-params (shifted key etc): keep only the first value
    return 1;
  }
  return 0;
}

// key code from ESC [ code ~ (also rxvt $ ^ @ finals)
static unsigned FlyKeyDecTildeBase(unsigned code)
{
  switch(code)
  {
    case 1: case 7: return FKB_HOME;
    case 2:         return FKB_INSERT;
    case 3:         return FKB_DELETE;
    case 4: case 8: return FKB_END;
    case 5:         return FKB_PGUP;
    case 6:         return FKB_PGDN;
    case 11: case 12: case 13: case 14: case 15:
      return FKB_F1 + (code - 11);
    case 17: case 18: case 19: case 20: case 21:
      return FKB_F6 + (code - 17);
    case 23: case 24:
      return FKB_F11 + (code - 23);
    default:
      return FKB_COUNT;   // F13+ or unknown
  }
}

// final letter shared by CSI and SS3 -> base key, or FKB_COUNT
static unsigned FlyKeyDecLetterBase(int final)
{
  switch(final)
  {
    case 'A': return FKB_UP;
    case 'B': return FKB_DOWN;
    case 'C': return FKB_RIGHT;
    case 'D': return FKB_LEFT;
    case 'H': return FKB_HOME;
    case 'F': return FKB_END;
    case 'P': return FKB_F1;
    case 'Q': return FKB_F2;
    case 'R': return FKB_F3;
    case 'S': return FKB_F4;
    case 'Z': return FKB_BACKTAB;
    default:  return FKB_COUNT;
  }
}

static flyKey_t FlyKeyDecDispatchCsi(sFlyKeyDec_t *pFlyKeyDec, int final)
{
  unsigned mods = FlyKeyDecDecodeMods(pFlyKeyDec->nParams >= 2 ? pFlyKeyDec->aParam[1] : 1u);
  unsigned base;

  if(pFlyKeyDec->fAlt)
    mods |= FKD_MOD_ALT;

  // private-marker sequences are terminal replies (DA, kitty flags, mouse): swallow
  if(pFlyKeyDec->priv != 0 || (pFlyKeyDec->inter != 0 && final != '$'))
    return FLY_KEY_NONE;

  base = FlyKeyDecLetterBase(final);
  if(base != FKB_COUNT)
  {
    // older Terminal.app profiles and some terminals omit the "1;": Esc [ 5 D = Ctrl-Left,
    // Esc [ 2 A = Shift-Up. A keyboard never sends a repeat count, so treat it as modifiers.
    if(pFlyKeyDec->nParams == 1 && pFlyKeyDec->aParam[0] >= 2 && pFlyKeyDec->aParam[0] <= 16 &&
       (final == 'A' || final == 'B' || final == 'C' || final == 'D' || final == 'H' || final == 'F'))
    {
      mods = FlyKeyDecDecodeMods(pFlyKeyDec->aParam[0]);
      if(pFlyKeyDec->fAlt)
        mods |= FKD_MOD_ALT;
    }
    return FlyKeyDecMapBase(base, mods);
  }

  switch(final)
  {
    case 'a': return FlyKeyDecMapBase(FKB_UP,    mods | FKD_MOD_SHIFT);   // rxvt Shift-arrows
    case 'b': return FlyKeyDecMapBase(FKB_DOWN,  mods | FKD_MOD_SHIFT);
    case 'c': return FlyKeyDecMapBase(FKB_RIGHT, mods | FKD_MOD_SHIFT);
    case 'd': return FlyKeyDecMapBase(FKB_LEFT,  mods | FKD_MOD_SHIFT);

    case '~': case '$': case '^': case '@':
      if(final == '$') mods |= FKD_MOD_SHIFT;                      // rxvt
      if(final == '^') mods |= FKD_MOD_CTRL;
      if(final == '@') mods |= FKD_MOD_SHIFT | FKD_MOD_CTRL;
      if(pFlyKeyDec->aParam[0] == 200)
      {
        pFlyKeyDec->fInPaste   = 1;
        pFlyKeyDec->pasteMatch = 0;
        return FLY_KEY_PASTE_BEGIN;
      }
      if(pFlyKeyDec->aParam[0] == 201)
        return FLY_KEY_PASTE_END;
      if(pFlyKeyDec->aParam[0] == 27 && pFlyKeyDec->nParams >= 3)               // xterm modifyOtherKeys
        return FlyKeyDecMapChar(pFlyKeyDec->aParam[2], mods);
      return FlyKeyDecMapBase(FlyKeyDecTildeBase(pFlyKeyDec->aParam[0]), mods);

    case 'u':                                                       // kitty / fixterms
      return FlyKeyDecMapChar(pFlyKeyDec->aParam[0], mods);

    default:
      return FLY_KEY_NONE;     // focus (I/O), keypad-5 (E), unknown: swallow
  }
}

static flyKey_t FlyKeyDecDispatchSs3(sFlyKeyDec_t *pFlyKeyDec, int final)
{
  static const char szKeypad[] = "*+,-./0123456789";   // ESC O j .. ESC O y
  unsigned param = 1;
  unsigned mods;
  unsigned base;

  // some terminals send ESC O 2 A (mods only) or ESC O 1;2 A
  if(pFlyKeyDec->nParams >= 2)
    param = pFlyKeyDec->aParam[1];
  else if(pFlyKeyDec->nBytes > 0)
    param = pFlyKeyDec->aParam[0];
  mods = FlyKeyDecDecodeMods(param);
  if(pFlyKeyDec->fAlt)
    mods |= FKD_MOD_ALT;

  base = FlyKeyDecLetterBase(final);
  if(base != FKB_COUNT)
    return FlyKeyDecMapBase(base, mods);
  if(final >= 'a' && final <= 'd')                                  // rxvt Ctrl-arrows
  {
    static const uint8_t aArrow[4] = { FKB_UP, FKB_DOWN, FKB_RIGHT, FKB_LEFT };
    return FlyKeyDecMapBase(aArrow[final - 'a'], mods | FKD_MOD_CTRL);
  }
  if(final == 'M')
    return FLY_KEY_ENTER;                                            // keypad Enter
  if(final == 'X')
    return (flyKey_t)'=';
  if(final >= 'j' && final <= 'y')
    return (flyKey_t)szKeypad[final - 'j'];
  return FLY_KEY_NONE;
}

/*-------------------------------------------------------------------------------------------------
  Initialize decoder state. Esc b / Esc f mean Alt-Left / Alt-Right on all platforms, exactly as
  in the original FlyKey sequence table (macOS Terminal.app sends them for Option-Left/Right).
  Other Alt-letters (Esc a, Esc c...) are still Alt-A, Alt-C...
*///-----------------------------------------------------------------------------------------------
static void FlyKeyDecInit(sFlyKeyDec_t *pFlyKeyDec)
{
  FlyKeyDecStartSeq(pFlyKeyDec, FKD_IDLE);
  pFlyKeyDec->fAlt       = 0;
  pFlyKeyDec->fInPaste   = 0;
  pFlyKeyDec->pasteMatch = 0;
  pFlyKeyDec->fEscBfWord = 1;      // as the original FlyKey table did, on every platform
}

/*-------------------------------------------------------------------------------------------------
  Returns non-zero if the decoder is in the middle of a sequence. The caller should then wait for
  the next byte with a short timeout and feed FKD_TIMEOUT if none arrives.
*///-----------------------------------------------------------------------------------------------
static int FlyKeyDecPending(const sFlyKeyDec_t *pFlyKeyDec)
{
  return (pFlyKeyDec->state != FKD_IDLE) || (pFlyKeyDec->fInPaste && pFlyKeyDec->pasteMatch);
}

/*-------------------------------------------------------------------------------------------------
  Feed one input byte (0-255) or FKD_TIMEOUT. Writes 0 or more decoded keys to aKeys (room for
  FKD_MAX_OUT is enough) and returns how many. Bytes that are not part of an Esc sequence,
  including UTF-8 bytes >= 0x80, come out unchanged so the caller's existing handling still works.
*///-----------------------------------------------------------------------------------------------
static unsigned FlyKeyDecFeed(sFlyKeyDec_t *pFlyKeyDec, int byte, flyKey_t *aKeys, unsigned maxKeys)
{
  unsigned n = 0;
  unsigned i;

  // bracketed paste: pass everything through literally until ESC [ 2 0 1 ~
  if(pFlyKeyDec->fInPaste)
  {
    if(byte != FKD_TIMEOUT && byte == mPasteEnd[pFlyKeyDec->pasteMatch])
    {
      if(++pFlyKeyDec->pasteMatch == sizeof(mPasteEnd))
      {
        pFlyKeyDec->fInPaste   = 0;
        pFlyKeyDec->pasteMatch = 0;
        FlyKeyDecEmit(FLY_KEY_PASTE_END, aKeys, maxKeys, &n);
      }
      return n;
    }
    for(i = 0; i < pFlyKeyDec->pasteMatch; ++i)
      FlyKeyDecEmit(mPasteEnd[i], aKeys, maxKeys, &n);
    pFlyKeyDec->pasteMatch = 0;
    if(byte == 27)
      pFlyKeyDec->pasteMatch = 1;
    else if(byte != FKD_TIMEOUT)
      FlyKeyDecEmit((flyKey_t)byte, aKeys, maxKeys, &n);
    return n;
  }

  switch(pFlyKeyDec->state)
  {
    case FKD_IDLE:
      if(byte == 27)
      {
        pFlyKeyDec->state = FKD_ESC;
        pFlyKeyDec->fAlt  = 0;
      }
      else if(byte != FKD_TIMEOUT)
        FlyKeyDecEmit((flyKey_t)byte, aKeys, maxKeys, &n);
      break;

    case FKD_ESC:
      if(byte == FKD_TIMEOUT)
      {
        FlyKeyDecEmit(FLY_KEY_ESC, aKeys, maxKeys, &n);      // lone Esc (or Esc Esc, as ned did)
        pFlyKeyDec->state = FKD_IDLE;
      }
      else if(byte == '[')
        FlyKeyDecStartSeq(pFlyKeyDec, FKD_CSI);
      else if(byte == 'O')
        FlyKeyDecStartSeq(pFlyKeyDec, FKD_SS3);
      else if(byte == 27)
      {
        if(pFlyKeyDec->fAlt)                                // 3rd Esc: flush one, keep waiting
          FlyKeyDecEmit(FLY_KEY_ESC, aKeys, maxKeys, &n);
        pFlyKeyDec->fAlt = 1;                               // Esc Esc [ A = Alt-Up (rxvt, Terminal.app)
      }
      else if(byte >= 0x80)
      {
        // Esc then a UTF-8 lead byte: Esc, then pass the byte through
        FlyKeyDecEmit(FLY_KEY_ESC, aKeys, maxKeys, &n);
        FlyKeyDecEmit((flyKey_t)byte, aKeys, maxKeys, &n);
        pFlyKeyDec->state = FKD_IDLE;
      }
      else
      {
        // Esc + key = Alt-key (Linux/WSL default, Mac with "Use Option as Meta")
        if(byte == '\r')
          FlyKeyDecEmit(FLY_KEY_SHIFT_ENTER, aKeys, maxKeys, &n);  // Esc CR: Shift-Return (macOS Terminal.app)
        else if(byte < ' ' && byte != 0)
          FlyKeyDecEmit((flyKey_t)byte, aKeys, maxKeys, &n);   // other Alt-control keys: drop Alt
        else
          FlyKeyDecEmit(FlyKeyDecAltChar(pFlyKeyDec, (unsigned)byte), aKeys, maxKeys, &n);
        pFlyKeyDec->state = FKD_IDLE;
      }
      break;

    case FKD_CSI:
    case FKD_SS3:
      if(byte == FKD_TIMEOUT)
      {
        if(pFlyKeyDec->nBytes == 0)                          // Esc [ or Esc O typed, nothing more
          FlyKeyDecEmit(pFlyKeyDec->state == FKD_CSI ? FLY_KEY_ALT_LEFT_BRACE : FLY_KEY_ALT_O, aKeys, maxKeys, &n);
        pFlyKeyDec->state = FKD_IDLE;                        // partial sequence: swallow
        break;
      }
      if(byte == 27)                                   // aborted: start over
      {
        pFlyKeyDec->state = FKD_ESC;
        pFlyKeyDec->fAlt  = 0;
        break;
      }
      if(pFlyKeyDec->state == FKD_CSI && pFlyKeyDec->nBytes == 0 && byte == '[')
      {
        pFlyKeyDec->state = FKD_LINUX;
        break;
      }
      ++pFlyKeyDec->nBytes;
      if(FlyKeyDecParamByte(pFlyKeyDec, byte))
        break;
      if(byte >= '<' && byte <= '?')                   // private marker
      {
        pFlyKeyDec->priv = (uint8_t)byte;
        break;
      }
      if(byte >= 0x20 && byte <= 0x2F && !(byte == '$' && pFlyKeyDec->priv == 0 && pFlyKeyDec->inter == 0))
      {
        pFlyKeyDec->inter = (uint8_t)byte;
        break;
      }
      if(byte == '$' || (byte >= 0x40 && byte <= 0x7E))
      {
        flyKey_t key = (pFlyKeyDec->state == FKD_CSI) ? FlyKeyDecDispatchCsi(pFlyKeyDec, byte)
                                                : FlyKeyDecDispatchSs3(pFlyKeyDec, byte);
        FlyKeyDecEmit(key, aKeys, maxKeys, &n);
      }
      pFlyKeyDec->state = FKD_IDLE;                          // final byte, or garbage: done
      pFlyKeyDec->fAlt  = 0;
      break;

    case FKD_LINUX:
      if(byte >= 'A' && byte <= 'E')
        FlyKeyDecEmit(FlyKeyDecMapBase(FKB_F1 + (unsigned)(byte - 'A'), 0), aKeys, maxKeys, &n);
      pFlyKeyDec->state = FKD_IDLE;
      break;

    default:
      pFlyKeyDec->state = FKD_IDLE;
      break;
  }
  return n;
}

static int                miNedInKeySeq;
static sFlyKeyDec_t       m_dec;                    // Esc sequence decoder state
static bool_t             m_fDecInit;
static flyKey_t           m_aEscKeys[FKD_MAX_OUT];  // decoded keys not yet returned
static unsigned           m_nEscKeys;
static unsigned           m_iEscKey;
static flyKey_t           m_rawPushback = FLY_KEY_NONE;
static uint8_t            m_aLastBytes[FLY_KEY_LAST_BYTES_MAX]; // raw bytes of last key (diagnostic)
static unsigned           m_nLastBytes;
static uint8_t            maFlyKeySeqFound[6];      // maximum of 6 sequences in key
static pfnFlyKeyIdle_t    m_pfnIdle       = NULL;
static void              *m_pIdleData     = NULL;

static bool_t             m_fMacroRecording;
static unsigned           m_MacroIndex;
static unsigned           m_MacroNumKeys;
static flyKey_t           m_aMacroKeys[FLY_KEY_MACRO_MAX];

// raw mode state: also read from signal handlers (see FlyKeyRawRestore())
static volatile sig_atomic_t  m_fRawEnabled;      // terminal is currently in raw mode
static volatile sig_atomic_t  m_fRawSuspended;    // raw mode was on when suspended (ctrl-z)
static volatile sig_atomic_t  m_fHaveOrigTerm;    // m_oldTerm is valid (stdin is a tty)
static struct termios         m_oldTerm;          // original settings, saved once
static struct termios         m_newTerm;          // raw settings

/*!------------------------------------------------------------------------------------------------
  Sets the idle function for when keyboard is idle. Useful for idle processing.

  The parameter `pData` must be persistent, as it's the data that is passed to the idle function.

  The idle function `pfnIdle` must be in the form of:

  ```c
  bool_t IdleFunction(void *pData);
  ```

  @param    pfnIdle   idle function, or NULL to turn off
  @param    pData     any peristent app data associated with idle
  @return   TRUE if the FLY_KEY_IDLE should be returned on idle
*///-----------------------------------------------------------------------------------------------
void FlyKeySetIdle(pfnFlyKeyIdle_t pfnIdle, void *pData)
{
  m_pfnIdle = pfnIdle;
  m_pIdleData = pData;
}

/*!------------------------------------------------------------------------------------------------
  Return TRUE if playing back the macro

  @return   TRUE if playing back the macro
*///-----------------------------------------------------------------------------------------------
bool_t FlyKeyInMacro(void)
{
  return (m_MacroIndex < m_MacroNumKeys) ? TRUE : FALSE;
}

/*!------------------------------------------------------------------------------------------------
  Currently recording the macro

  @return   TRUE if recording
*///-----------------------------------------------------------------------------------------------
bool_t FlyKeyMacroRecording(void)
{
  return m_fMacroRecording;
}

/*!------------------------------------------------------------------------------------------------
  Play the macro (if any)

  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyKeyMacroPlay(void)
{
  if(FlyKeyMacroRecording())
    FlyKeyMacroEndRecord();
  m_MacroIndex = 0;
}

/*!------------------------------------------------------------------------------------------------
  Brings the macro state machine back to factory condition (nothing recorded, everything stopped

  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyKeyMacroClear(void)
{
  m_MacroIndex = m_MacroNumKeys = 0;
  m_fMacroRecording = FALSE;
}

/*!------------------------------------------------------------------------------------------------
  Record the macro

  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyKeyMacroRecord(void)
{
  FlyKeyMacroClear();
  m_fMacroRecording = TRUE;
}

/*!------------------------------------------------------------------------------------------------
  Record the macro

  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyKeyMacroEndRecord(void)
{
  // whatever ended the record, don't include in the list of keys
  if(m_MacroNumKeys)
    --m_MacroNumKeys;
  m_MacroIndex = m_MacroNumKeys;
  m_fMacroRecording = FALSE;
}

/*!------------------------------------------------------------------------------------------------
  Add a key to the macro sequence. Playback remains stopped.

  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyKeyMacroAddKey(flyKey_t key)
{
  if(m_MacroNumKeys < FLY_KEY_MACRO_MAX)
  {
    m_aMacroKeys[m_MacroNumKeys] = key;
    ++m_MacroNumKeys;
    m_MacroIndex = m_MacroNumKeys;
  }
}

/*!------------------------------------------------------------------------------------------------
  Get the current macro key sequence

  @param    pNumKeys    pointer to returned # of keys
  @return   a pointer to the key sequence and the number of keys
*///-----------------------------------------------------------------------------------------------
const flyKey_t *FlyKeyMacroGet(unsigned *pNumKeys)
{
  *pNumKeys = m_MacroNumKeys;
  return m_aMacroKeys;
}

/*-------------------------------------------------------------------------------------------------
  Called after an Esc byte. Feeds the following bytes to the generic decoder until the sequence
  is complete, or until FlyKeyRawGetKey() times out (1/10th sec), which resolves a lone Esc or
  Esc+key (Alt-key). Returns the first decoded key, or FLY_KEY_NONE if the sequence was unknown.
-------------------------------------------------------------------------------------------------*/
static flyKey_t FlyKeyGetEscKey(void)
{
  flyKey_t  b;

  if(!m_fDecInit)
  {
    FlyKeyDecInit(&m_dec);
    m_fDecInit = TRUE;
  }
  m_iEscKey  = 0;
  m_nEscKeys = FlyKeyDecFeed(&m_dec, FLY_KEY_ESC, m_aEscKeys, FKD_MAX_OUT);
  while(FlyKeyDecPending(&m_dec))
  {
    b = FlyKeyRawGetKey();
    if(b >= 0x80 && b != FLY_KEY_NONE)
    {
      // Esc then UTF-8 (macOS Option key): resolve the Esc, let the table handle the UTF-8
      m_rawPushback = b;
      if(m_nLastBytes)
        --m_nLastBytes;                     // byte belongs to the next key
      b = FLY_KEY_NONE;
    }
    m_nEscKeys += FlyKeyDecFeed(&m_dec, (b == FLY_KEY_NONE) ? FKD_TIMEOUT : (int)b,
                                &m_aEscKeys[m_nEscKeys], FKD_MAX_OUT - m_nEscKeys);
  }
  return (m_iEscKey < m_nEscKeys) ? m_aEscKeys[m_iEscKey++] : FLY_KEY_NONE;
}

/*!------------------------------------------------------------------------------------------------
  Gets a key from either the macro system (if playing back), or from the raw terminal.

  @return   key code (0-255). See ::flyKey_t
*///-----------------------------------------------------------------------------------------------
flyKey_t FlyKeyGetKey(void)
{
  flyKey_t  key;

  // play the macro
  if(FlyKeyInMacro())
  {
    key = m_aMacroKeys[m_MacroIndex];
    ++m_MacroIndex;
    m_nLastBytes = 0;                       // not from the terminal
  }

  else
  {
    // keep waiting until an actual key
    do
    {
      if(m_iEscKey < m_nEscKeys)
        key = m_aEscKeys[m_iEscKey++];      // already decoded by FlyKeyGetEscKey()
      else
      {
        m_nLastBytes = 0;
        if(m_rawPushback != FLY_KEY_NONE)
        {
          key = m_rawPushback;
          m_rawPushback = FLY_KEY_NONE;
          m_aLastBytes[m_nLastBytes++] = (uint8_t)key;
        }
        else
          key = FlyKeyRawGetKey();          // if no key, returns FLY_KEY_NONE

        // Esc sequences (arrows, Shift-arrows, PgUp, Fn keys...) use the generic decoder
        if(key == FLY_KEY_ESC)
          key = FlyKeyGetEscKey();

        // UTF-8 sequences (e.g. macOS Option keys) still use the sequence table
        else if(key != FLY_KEY_NONE)
        {
          miNedInKeySeq = 0;
          while(FlyKeyInSequence(&key))
            key = FlyKeyRawGetKey();
        }
      }

      // if user installed an idle function... See FlyKeySetIdle()
      if(m_pfnIdle && key == FLY_KEY_NONE)
      {
        // user returns TRUE to pass the idle key up
        if((*m_pfnIdle)(m_pIdleData))
        {
          key = FLY_KEY_IDLE;
          break;
        }
      }

    } while(key == FLY_KEY_NONE);

    // if recording, add the key
    if((key != FLY_KEY_IDLE) && FlyKeyMacroRecording())
      FlyKeyMacroAddKey(key);
  }

  return key;
}

/*!------------------------------------------------------------------------------------------------
  Gets name of the Ned Key in string form (e.g "Ctrl-A" or "Fn-12").

  Note: the name is built on the fly, so copy the string if it must be persistent or when using
  multithreading.

  If the key code is not valid, returns an empty string "".

  @param    key     The key code
  @return   string name of key code, or "" if not a valid key code
*///-----------------------------------------------------------------------------------------------
const char * FlyKeyName(flyKey_t key)
{
  static char   szKeyName[12];
  const  char  *pszKeyName;
  int           i;

  // assume we must build key name
  pszKeyName    = (const char *)szKeyName;
  szKeyName[0]  = 0;

  // is keyname in the sequence array? use it
  i = FlyKeyIsFoundInSeqArray(key);
  if( i != -1 )
  {
    pszKeyName = maFlyKeySequences[i].szName;
  }
  else
  {
    // is keyname in the keyname array? use it
    i = FlyKeyIsFoundInKeyNameArray(key);
    if( i != -1 )
    {
      pszKeyName = maFlyKeyNames[i].szName;
    }

    // keyname not in either array, build it
    else
    {
      if( (key >= FLY_KEY_CTRL_A) && (key <= FLY_KEY_CTRL_Z) )
      {
        sprintf(szKeyName, "Ctrl-%c", 'A' + (key - FLY_KEY_CTRL_A));
      }
      else if( (key >= ' ') && (key <= '~') )
      {
        sprintf(szKeyName, "%c", key);
      }
    }
  }

  return pszKeyName;
}

/*!----------------------------------------------------------------------------------
  Return the nedKey code that matches the name, or FLY_KEY_NONE if no match.

  @param[in]    szName     The key code.
  @return       The nedKey that matches the name. See ::flyKey_t, or FLY_KEY_NONE
*///---------------------------------------------------------------------------------
flyKey_t FlyKeyFromName(const char *szName)
{
  static char   szKeyName[8];
  flyKey_t      key     = FLY_KEY_NONE;
  bool_t        fFound  = FALSE;
  unsigned      i;

  if(szName != NULL)
  {
    // first check the key sequences
    for(i=0; i<NumElements(maFlyKeySequences); ++i)
    {
      if( strcmp(maFlyKeySequences[i].szName, szName) == 0 )
      {
        key    = maFlyKeySequences[i].key;
        fFound = TRUE;
        break;
      }
    }

    // next check the keyname array
    if(!fFound)
    {
      for(i=0; i<NumElements(maFlyKeyNames); ++i)
      {
        if( strcmp(maFlyKeyNames[i].szName, szName) == 0 )
        {
          key    = maFlyKeyNames[i].key;
          fFound = TRUE;
          break;
        }
      }
    }

    // ctrl keys
    if(!fFound)
    {
      for(i=FLY_KEY_CTRL_A; i<= FLY_KEY_CTRL_Z; ++i)
      {
        sprintf(szKeyName, "Ctrl-%c", (char)('A'+(i-1)));
        if( strcmp(szKeyName, szName) == 0 )
        {
          key    = (flyKey_t)i;
          fFound = TRUE;
          break;
        }
      }
    }

    // printable ascii keys
    if(!fFound)
    {
      for(i=' '; i<= '~'; ++i)
      {
        sprintf(szKeyName, "%c", (char)i);
        if( strcmp(szKeyName, szName) == 0 )
        {
          key    = (flyKey_t)i;
          fFound = TRUE;
          break;
        }
      }
    }
  }

  return key;
}

/*-------------------------------------------------------------------------------------------------
  Is this key found in the sequence array?
-------------------------------------------------------------------------------------------------*/
static bool_t FlyKeyInSequence(flyKey_t *pKey)
{
  int i;

  // look for this key sequence in the array
  maFlyKeySeqFound[miNedInKeySeq++] = *pKey;
  i = FlyKeyFindBytesInSeqArray(miNedInKeySeq, maFlyKeySeqFound);
  if(i != -1 )
  {
    if(maFlyKeySequences[i].len == miNedInKeySeq)
    {
      *pKey = maFlyKeySequences[i].key;
      return FALSE;
    }
    return TRUE;
  }
  return FALSE;
}

/*-------------------------------------------------------------------------
  Is this key found in the sequence array?
-------------------------------------------------------------------------*/
static int FlyKeyFindBytesInSeqArray(int len, uint8_t *pKeySeq)
{
  int i;

  // printf("NedFindBytesInSeqArray(len %d) ", len);
  for(i=0; i<(int)NumElements(maFlyKeySequences); ++i)
  {
    if( (maFlyKeySequences[i].len >= len) && 
        (memcmp(pKeySeq, maFlyKeySequences[i].pKeySeq, len) == 0) )
    {
      // printf("  found %d\r\n", i);
      // fflush(stdout);
      return i; // found a match, return the index
    }
  }
  // printf("  not found\r\n");
  // fflush(stdout);
  return -1;  // no match
}

/*-------------------------------------------------------------------------
  Is this key found in the sequence array?
-------------------------------------------------------------------------*/
static int FlyKeyIsFoundInSeqArray(flyKey_t key)
{
  int i;
  for(i=0; i<(int)NumElements(maFlyKeySequences); ++i)
  {
    if(maFlyKeySequences[i].key == key)
      return i;
  }
  return -1;
}

/*-------------------------------------------------------------------------
  Is this key found in the keyname array?
-------------------------------------------------------------------------*/
static int FlyKeyIsFoundInKeyNameArray(flyKey_t key)
{
  int i;
  for(i=0; i<(int)NumElements(maFlyKeyNames); ++i)
  {
    if(maFlyKeyNames[i].key == key)
      return i;
  }
  return -1;
}

/*-------------------------------------------------------------------------------------------------
  Restore the original terminal settings. Registered with FlySigAddRestore(), so it is called on
  normal exit (sig 0), on fatal signals and on suspend (SIGTSTP). Must be async-signal-safe and
  idempotent: uses only tcsetattr().
-------------------------------------------------------------------------------------------------*/
static void FlyKeyRawRestore(int sig)
{
  if(m_fRawEnabled)
  {
    m_fRawEnabled   = FALSE;
    m_fRawSuspended = (sig == SIGTSTP) ? TRUE : FALSE;
    if(m_fHaveOrigTerm)
      tcsetattr(STDIN_FILENO, (sig == 0) ? TCSADRAIN : TCSANOW, &m_oldTerm);
    // Note: if FlyKey ever enables terminal modes by escape sequence (e.g. bracketed paste
    // "\033[?2004h" or kitty keyboard), write() the matching disable sequence here.
  }
}

/*-------------------------------------------------------------------------------------------------
  Called on SIGCONT (fg) after a suspend: go back into raw mode if it was on. Async-signal-safe.
-------------------------------------------------------------------------------------------------*/
static void FlyKeyRawResume(int sig)
{
  (void)sig;
  if(m_fRawSuspended)
  {
    m_fRawSuspended = FALSE;
    if(m_fHaveOrigTerm)
      tcsetattr(STDIN_FILENO, TCSANOW, &m_newTerm);
    m_fRawEnabled = TRUE;
  }
}

/*!------------------------------------------------------------------------------------------------
  Enable raw mode if not already enabled. Raw mode then stays on (it is no longer toggled for each
  read), until FlyKeyRawDisable() or the program exits.

  The original terminal settings are saved once, the first time. The terminal is ALWAYS restored
  to them on exit: normal exit (atexit), crash or kill (SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL,
  SIGINT, SIGTERM, SIGHUP, SIGQUIT), and is restored on suspend (SIGTSTP) and back to raw on
  resume (SIGCONT). This uses FlySignal, see FlySigAddRestore().

  Raw mode is for input only: output processing (OPOST) is left as it was, so "\n" still does a
  newline + carriage return with printf().

  ISIG is off (cfmakeraw()), and is never turned back on while raw, so Ctrl-C, Ctrl-Z and
  Ctrl-\ arrive as keys FLY_KEY_CTRL_C (3), FLY_KEY_CTRL_Z (26) and FLY_KEY_CTRL_BACKSLASH (28),
  not as SIGINT, SIGTSTP or SIGQUIT. The signal handlers only see signals sent by other processes
  (kill) or crashes. Call FlyKeyRawEnable() at program start so these keys are never signals.

  Safe to call any number of times. If stdin is not a terminal, this does nothing harmful.

  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyKeyRawEnable(void)
{
  if(!m_fRawEnabled)
  {
    if(!m_fHaveOrigTerm && tcgetattr(STDIN_FILENO, &m_oldTerm) == 0)
    {
      m_newTerm = m_oldTerm;
      cfmakeraw(&m_newTerm);
      m_newTerm.c_oflag     = m_oldTerm.c_oflag;  // input raw only, keep output processing
      m_newTerm.c_lflag    &= ~ISIG;              // (cfmakeraw does this) ctrl-c is a key
      m_newTerm.c_cc[VMIN]  = 0;                  // read() returns after 1/10th sec if no key
      m_newTerm.c_cc[VTIME] = 1;
      m_fHaveOrigTerm = TRUE;
    }

    // register before going raw, so there is never a window where raw mode can't be undone
    FlySigAddRestore(FlyKeyRawRestore, FlyKeyRawResume);

    m_fRawSuspended = FALSE;
    if(m_fHaveOrigTerm)
      tcsetattr(STDIN_FILENO, TCSADRAIN, &m_newTerm);
    m_fRawEnabled = TRUE;
  }
}

/*!------------------------------------------------------------------------------------------------
  Go back to original terminal settings, for example before using fgets() or running a shell
  command. Raw mode is enabled again by the next FlyKeyGetKey() or FlyKeyRawGetKey().

  There is no need to call this before exit, as the terminal is restored automatically on exit,
  crash or kill, but it is harmless to do so. Safe to call any number of times.

  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyKeyRawDisable(void)
{
  if(m_fRawEnabled)
  {
    fflush(stdout);
    FlyKeyRawRestore(0);
  }
  m_fRawSuspended = FALSE;
}

/*!------------------------------------------------------------------------------------------------
  Returns the raw key code from the read() function, one byte at a time. Waits only 1/10th of a
  second and, if no key is available, returns psudo key FLY_KEY_NONE.

  This places the console in raw mode (once) and leaves it there. See FlyKeyRawEnable().

  Some keys are multi-byte, for examples arrows. Since some of the multi-byte sequences begin with
  Esc (27), the only way to tell if it's an Esc or an arrow is if a FLY_KEY_NONE occurs after the
  Esc key. See also ::flyKey_t.

  @return   FLY_KEY_NONE or key value
*///-----------------------------------------------------------------------------------------------
flyKey_t FlyKeyRawGetKey(void)
{
  static uint8_t    aBuf[10];
  static unsigned   i     = 0;
  static unsigned   len   = 0;
  uint8_t           key   = FLY_KEY_NONE;
  ssize_t           n;

  if(i >= len)
  {
    i   = 0;
    fflush(stdout);
    FlyKeyRawEnable();                  // no-op if already on; raw mode stays on after read
    n   = read(STDIN_FILENO, aBuf, sizeof(aBuf));
    len = (n > 0) ? (unsigned)n : 0;    // read() returns -1 on error/EINTR (e.g. SIGWINCH)
  }

  // len may be 0 after read, or this may be from a previous read
  if(i < len)
  {
    key = aBuf[i];
    ++i;
    if(m_nLastBytes < FLY_KEY_LAST_BYTES_MAX)
      m_aLastBytes[m_nLastBytes++] = key;
  }

  return key;
}

/*!------------------------------------------------------------------------------------------------
  Diagnostic: returns the raw bytes read from the terminal for the key most recently returned by
  FlyKeyGetKey(), e.g. 1b 5b 36 7e for PgDn. Use this to see exactly what a terminal sends for a
  key (see test_key FlyTestKey). Keys from a macro report 0 bytes; the 2nd+ key decoded from a single
  sequence, report the bytes of the read that produced them.

  @param    pBytes    buffer to receive the bytes, or NULL to just get the count
  @param    size      size of pBytes buffer
  @return   number of bytes copied (or available if pBytes is NULL)
*///-----------------------------------------------------------------------------------------------
unsigned FlyKeyLastBytes(uint8_t *pBytes, unsigned size)
{
  unsigned  n = m_nLastBytes;
  if(pBytes == NULL)
    return n;
  if(n > size)
    n = size;
  if(n)
    memcpy(pBytes, m_aLastBytes, n);
  return n;
}

/*!------------------------------------------------------------------------------------------------
  Decode a complete escape (or other) sequence already in memory, as the same decoder FlyKeyGetKey
  uses, and return the first key. A timeout is fed after the last byte so a trailing Esc or a
  partial CSI still resolves. Does not change the live FlyKeyGetKey() decoder state.

  @param    pBytes    the bytes, e.g. ESC [ 1 ; 6 D
  @param    nBytes    number of bytes
  @return   first decoded key, or FLY_KEY_NONE
*///-----------------------------------------------------------------------------------------------
flyKey_t FlyKeyDecodeSeq(const uint8_t *pBytes, unsigned nBytes)
{
  sFlyKeyDec_t  dec;
  unsigned      iSeq;
  flyKey_t      aKeys[FKD_MAX_OUT];
  unsigned      n = 0;
  unsigned      i;

  if(pBytes == NULL || nBytes == 0)
    return FLY_KEY_NONE;

  // macOS Option keys arrive as UTF-8 (e.g. e2 80 93 = Alt--). FlyKeyGetKey() matches those
  // with the sequence table, so do the same here for a whole UTF-8 sequence.
  if(pBytes[0] >= 0x80)
  {
    for(iSeq = 0; iSeq < NumElements(maFlyKeySequences); ++iSeq)
    {
      if(maFlyKeySequences[iSeq].len == nBytes &&
         memcmp(maFlyKeySequences[iSeq].pKeySeq, pBytes, nBytes) == 0)
        return maFlyKeySequences[iSeq].key;
    }
  }

  FlyKeyDecInit(&dec);
  for(i = 0; i < nBytes && n < FKD_MAX_OUT; ++i)
    n += FlyKeyDecFeed(&dec, (int)pBytes[i], &aKeys[n], FKD_MAX_OUT - n);
  if(FlyKeyDecPending(&dec) && n < FKD_MAX_OUT)
    n += FlyKeyDecFeed(&dec, FKD_TIMEOUT, &aKeys[n], FKD_MAX_OUT - n);
  return n ? aKeys[0] : FLY_KEY_NONE;
}
