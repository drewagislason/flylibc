/*!************************************************************************************************
  @file FLyTestKey.c

  @brief  Unit test for key functions
  @copyright 2022 Drew Gislason
  @ingroup test
*///***********************************************************************************************
#include <termios.h>
#include <unistd.h>
#include "FlyTest.h"
#include "FlyKeyPrompt.h"

// print "key 135 = PgDn          bytes: 1b 5b 36 7e"
static void PrintKeyAndBytes(flyKey_t key)
{
  uint8_t   aBytes[FLY_KEY_LAST_BYTES_MAX];
  unsigned  i, n;

  n = FlyKeyLastBytes(aBytes, sizeof(aBytes));
  FlyTestPrintf("key %3u = %-20s bytes:", key, FlyKeyName(key));
  for(i = 0; i < n; ++i)
    FlyTestPrintf(" %02x", aBytes[i]);
  FlyTestPrintf("\n");
}

/*!------------------------------------------------------------------------------------------------
  Test getting keys and presenting valuye and name
*///-----------------------------------------------------------------------------------------------
void FlyTestKey(void)
{
  flyKey_t  key;

  FlyTestBegin();

  FlyTestPrintf("Press any key. Press ENTER to quit (pass). Press ESC to fail.\n");
  FlyTestPrintf("Each line shows the key and the raw bytes (hex) the terminal sent for it.\n");
  while(1)
  {
    key = FlyKeyGetKey();
    PrintKeyAndBytes(key);
    if(key == FLY_KEY_ENTER)
      break;
    if(key == FLY_KEY_ESC)
      FlyTestFailed();
  }

  FlyTestPassed();
  FlyTestEnd();
}

bool_t KeyIdle(void *pData)
{
  static  unsigned   col    = 0;
  size_t            *pCount = pData;

  if(pCount)
    *pCount += 1;

  FlyTestPrintf(".");
  fflush(stdout);

  ++col;
  if(col >= 80)
  {
    FlyTestPrintf("\n");
    col = 0;
  }

  return FALSE;
}

/*!------------------------------------------------------------------------------------------------
  Test casse: verify idle function is called
*///-----------------------------------------------------------------------------------------------
void FlyTestKeyIdle(void)
{
  flyKey_t  key;
  size_t    idleCount;

  FlyTestBegin();

  FlyTestPrintf("Idle should print '.'. Press ENTER to quit (pass). Press ESC to fail.\n");
  idleCount = 0;
  FlyKeySetIdle(KeyIdle, &idleCount);

  while(1)
  {
    key = FlyKeyGetKey();
    FlyTestPrintf("key %u = %s\n", key, FlyKeyName(key));
    if(key == FLY_KEY_ENTER)
      break;
    if(key == FLY_KEY_ESC)
      FlyTestFailed();
  }

  FlyTestPrintf("idleCount %zu\n", idleCount);
  if(idleCount == 0)
    FlyTestFailed();

  FlyTestPassed();
  FlyTestEnd();

  FlyKeySetIdle(NULL, NULL);
}

/*!------------------------------------------------------------------------------------------------
  Test case: Ctrl-C, Ctrl-Z and Ctrl-\ must arrive as keys (3, 26, 28), NOT as SIGINT, SIGTSTP or
  SIGQUIT, as editors (e.g. ned) use them for copy/paste. Raw mode keeps ISIG off. If ISIG were on,
  Ctrl-C would kill this test rather than fail it.
*///-----------------------------------------------------------------------------------------------
void FlyTestKeyCtrl(void)
{
  static const flyKey_t aExpected[] = { FLY_KEY_CTRL_C, FLY_KEY_CTRL_Z, FLY_KEY_CTRL_BACKSLASH };
  struct termios  term;
  flyKey_t        key;
  unsigned        n = 0;

  FlyTestBegin();

  FlyTestPrintf("Press Ctrl-C, Ctrl-Z, Ctrl-\\ then ENTER (pass). Press ESC to fail.\n");
  while(1)
  {
    key = FlyKeyGetKey();
    if(key == FLY_KEY_IDLE)
      continue;

    // raw mode is now on: verify the terminal won't turn ctrl keys into signals
    if(n == 0 && tcgetattr(STDIN_FILENO, &term) == 0 && (term.c_lflag & ISIG))
    {
      FlyTestPrintf("ISIG is on in raw mode\n");
      FlyTestFailed();
    }

    FlyTestPrintf("key %u = %s\n", key, FlyKeyName(key));
    if(key == FLY_KEY_ENTER)
      break;
    if(key == FLY_KEY_ESC || n >= NumElements(aExpected) || key != aExpected[n])
      FlyTestFailed();
    ++n;
  }
  if(n != NumElements(aExpected))
    FlyTestFailed();

  FlyTestPassed();
  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Manual: generate each of the 24 arrow keys, {Left, Right, Up, Down} x {plain, Ctrl, Alt, Shift,
  Ctrl-Shift, Alt-Shift}. Alt is Option on a Mac. For each key, the test asks for it, shows the
  key name and raw bytes received, and asks again if the wrong key arrives. Press Esc to skip a key
  the terminal can't send (the test then fails and lists the missing keys). See FlyKey.h for the
  sequences each key needs, e.g. to bind in macOS Terminal.app Settings/Profiles/Keyboard.
*///-----------------------------------------------------------------------------------------------
void FlyTestKeyArrows(void)
{
  static const flyKey_t aKeys[] =
  {
    FLY_KEY_LEFT,  FLY_KEY_CTRL_LEFT,  FLY_KEY_ALT_LEFT,  FLY_KEY_SHIFT_LEFT,
    FLY_KEY_CTRL_SHIFT_LEFT,  FLY_KEY_ALT_SHIFT_LEFT,
    FLY_KEY_RIGHT, FLY_KEY_CTRL_RIGHT, FLY_KEY_ALT_RIGHT, FLY_KEY_SHIFT_RIGHT,
    FLY_KEY_CTRL_SHIFT_RIGHT, FLY_KEY_ALT_SHIFT_RIGHT,
    FLY_KEY_UP,    FLY_KEY_CTRL_UP,    FLY_KEY_ALT_UP,    FLY_KEY_SHIFT_UP,
    FLY_KEY_CTRL_SHIFT_UP,    FLY_KEY_ALT_SHIFT_UP,
    FLY_KEY_DOWN,  FLY_KEY_CTRL_DOWN,  FLY_KEY_ALT_DOWN,  FLY_KEY_SHIFT_DOWN,
    FLY_KEY_CTRL_SHIFT_DOWN,  FLY_KEY_ALT_SHIFT_DOWN
  };
  bool_t    aSkipped[NumElements(aKeys)];
  char      szWant[24];
  flyKey_t  key;
  unsigned  i;
  unsigned  nSkipped = 0;

  FlyTestBegin();

  FlyTestPrintf("Press each key asked for (Alt = Option on Mac). Esc skips a key the terminal can't send.\n");
  for(i = 0; i < NumElements(aKeys); ++i)
  {
    aSkipped[i] = FALSE;
    strncpy(szWant, FlyKeyName(aKeys[i]), sizeof(szWant) - 1);
    szWant[sizeof(szWant) - 1] = '\0';
    FlyTestPrintf("%2u/%u Press %-18s ", i + 1, (unsigned)NumElements(aKeys), szWant);
    while(1)
    {
      key = FlyKeyGetKey();
      if(key == FLY_KEY_IDLE)
        continue;
      if(key == aKeys[i])
      {
        FlyTestPrintf("ok   ");
        PrintKeyAndBytes(key);
        break;
      }
      if(key == FLY_KEY_ESC)
      {
        FlyTestPrintf("SKIPPED\n");
        aSkipped[i] = TRUE;
        ++nSkipped;
        break;
      }
      FlyTestPrintf("got  ");
      PrintKeyAndBytes(key);
      FlyTestPrintf("      Press %-18s (or Esc to skip) ", szWant);
    }
  }

  if(nSkipped)
  {
    FlyTestPrintf("%u key(s) not generated:", nSkipped);
    for(i = 0; i < NumElements(aKeys); ++i)
      if(aSkipped[i])
        FlyTestPrintf(" %s", FlyKeyName(aKeys[i]));
    FlyTestPrintf("\n");
    FlyTestFailed();
  }

  FlyTestPassed();
  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Manual diagnostic: shows exactly what the terminal sends, one line per key press, in hex and as
  text, with no decoding at all. Use it to report what a key sends, e.g. Option-Down in macOS
  Terminal.app. Press ENTER (0d alone) to quit (pass).
*///-----------------------------------------------------------------------------------------------
void FlyTestKeyRawBytes(void)
{
  uint8_t   aBytes[64];
  unsigned  n = 0;
  unsigned  i;
  flyKey_t  b;

  FlyTestBegin();

  FlyTestPrintf("Press keys to see the raw bytes they send (hex, then text). ENTER alone quits.\n");
  while(1)
  {
    b = FlyKeyRawGetKey();          // FLY_KEY_NONE after 1/10th second without a byte
    if(b != FLY_KEY_NONE && n < sizeof(aBytes))
    {
      aBytes[n++] = (uint8_t)b;
      continue;
    }
    if(n == 0)
      continue;

    // end of one key press: print it
    FlyTestPrintf("%2u byte%s:", n, (n == 1) ? " " : "s");
    for(i = 0; i < n; ++i)
      FlyTestPrintf(" %02x", aBytes[i]);
    FlyTestPrintf("   ");
    for(i = 0; i < n; ++i)
    {
      if(aBytes[i] == 0x1b)
        FlyTestPrintf("ESC ");
      else if(aBytes[i] < ' ' || aBytes[i] >= 0x7f)
        FlyTestPrintf("\\x%02x ", aBytes[i]);
      else
        FlyTestPrintf("%c", aBytes[i]);
    }
    FlyTestPrintf("\n");
    if(n == 1 && aBytes[0] == '\r')
      break;
    n = 0;
  }

  FlyTestPassed();
  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Test prompt automated
*///-----------------------------------------------------------------------------------------------
void FlyTestKeyPrompt(void)
{
  hFlyKeyPrompt_t   hPrompt = NULL;
  char             *psz;
  int               len;
  #define SZ_SIZE   8

  FlyTestBegin();

  hPrompt = FlyKeyPromptNew(SZ_SIZE, NULL);

  if(!FlyKeyPromptIsPrompt(hPrompt))
  {
    FlyTestFailed();
  }
  if(FlyKeyPromptSize(hPrompt) != SZ_SIZE)
  {
    FlyTestFailed();
  }

  psz = FlyKeyPromptGets(hPrompt);
  if(psz == NULL || strlen(psz) != 0)
  {
    FlyTestFailed();
  }

  // verify we can feed a key
  if(FlyKeyPromptFeed(hPrompt, 'a') != -1 || *psz != 'a' || strlen(psz) != 1)
  {
    printf("psz %s, len %zu\n", psz, strlen(psz));
    FlyTestFailed();
  }

  // feed two more
  FlyKeyPromptFeed(hPrompt, 'b');
  len = FlyKeyPromptFeed(hPrompt, 'c');
  if(len != -1 || strcmp(psz, "abc") != 0)
  {
    FlyTestFailed();
  }

  // test feed of enter
  len = FlyKeyPromptFeed(hPrompt, FLY_KEY_ENTER);
  if(len != 3 || strcmp(FlyKeyPromptGets(hPrompt), "abc") != 0)
  {
    FlyTestFailed();
  }

  // test clear
  FlyKeyPromptClear(hPrompt);
  if(strlen(FlyKeyPromptGets(hPrompt)) != 0)
  {
    FlyTestFailed();
  }

  FlyTestEnd();

  // cleanup
  if(hPrompt)
    FlyKeyPromptFree(hPrompt);
}

/*!------------------------------------------------------------------------------------------------
  Test prompt manual
*///-----------------------------------------------------------------------------------------------
void FlyTestKeyPrompt2(void)
{
  hFlyKeyPrompt_t   hPrompt = NULL;
  char             *psz;
  flyKey_t          c;
  int               ret;
  #define SZ_SIZE   8

  FlyTestBegin();


  hPrompt = FlyKeyPromptNew(SZ_SIZE, "dude!");
  if(!FlyKeyPromptIsPrompt(hPrompt))
  {
    FlyTestFailed();
  }

  psz = FlyKeyPromptGets(hPrompt);
  if(psz == NULL || strcmp(psz, "dude!") != 0)
  {
    FlyTestFailed();
  }

  FlyTestPrintf("\nPress Esc\n\n> ");
  FlyKeyPromptRedraw(hPrompt);
  while(1)
  {
    c = FlyKeyGetKey();
    ret = FlyKeyPromptFeed(hPrompt, c);
    if(ret == -2)
      break;
    else
    {
      FlyTestPrintf("\n");
      FlyTestFailed();
    }
  }

  FlyTestPrintf("\nTry Ctrl-A, Ctrl-B, Ctrl-F, Ctrl-K, Ctrl-E. Press Enter to 'pass', Esc to 'fail'\n\n> ");
  FlyKeyPromptRedraw(hPrompt);
  while(1)
  {
    c = FlyKeyGetKey();
    ret = FlyKeyPromptFeed(hPrompt, c);
    if(ret == -2)
    {
      FlyTestPrintf("\n");
      FlyTestFailed();
    }
    else if(ret >= 0)
    {
      FlyTestPrintf(", len %d\n", ret);
      FlyTestPassed();
    }
  }

  FlyTestEnd();

  // cleanup
  if(hPrompt)
    FlyKeyPromptFree(hPrompt);
}

/*!------------------------------------------------------------------------------------------------
  Non-interactive dump: print each key (code, name, raw bytes) until Enter. Used by the pty/tmux
  and macOS Terminal.app harnesses to check every combo without a human. Enter ends the test
  (pass). Esc fails it.
*///-----------------------------------------------------------------------------------------------
void FlyTestKeyDump(void)
{
  flyKey_t  key;

  FlyTestBegin();

  FlyTestPrintf("DUMP: press keys, ENTER to finish (pass), ESC to fail.\n");
  while(1)
  {
    key = FlyKeyGetKey();
    if(key == FLY_KEY_IDLE)
      continue;
    PrintKeyAndBytes(key);
    if(key == FLY_KEY_ENTER)
      break;
    if(key == FLY_KEY_ESC)
      FlyTestFailed();
  }

  FlyTestPassed();
  FlyTestEnd();
}

int main(int argc, const char *argv[])
{
  const char          szName[] = "test_key";
  const sTestCase_t   aTestCases[] =
  { 
    { "FlyTestKey",         FlyTestKey,       "M"   },
    { "FlyTestKeyIdle",     FlyTestKeyIdle,   "M"   },
    { "FlyTestKeyCtrl",     FlyTestKeyCtrl,   "M"   },
    { "FlyTestKeyRawBytes", FlyTestKeyRawBytes, "M" },
    { "FlyTestKeyArrows",   FlyTestKeyArrows, "M"   },
    { "FlyTestKeyDump",     FlyTestKeyDump,   "M"   },
    { "FlyTestKeyPrompt",   FlyTestKeyPrompt },
    { "FlyTestKeyPrompt2",  FlyTestKeyPrompt2, "M"  },
  };
  hTestSuite_t        hSuite;
  int                 ret;

  FlyTestInit(szName, argc, argv);
  hSuite = FlyTestNew(szName, NumElements(aTestCases), aTestCases);
  FlyTestRun(hSuite);
  ret = FlyTestSummary(hSuite);
  FlyTestFree(hSuite);

  return ret;
}
