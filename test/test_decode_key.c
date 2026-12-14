/*!************************************************************************************************
  @file test_decode_key.c

  @brief  Automated decoder tests for every FlyKey cursor/nav combo
  @copyright 2022 Drew Gislason
  @ingroup test

  Reads flykey_sequences.tsv (the single source of truth shared with
  flykey_terminal_bindings.sh) and checks that each sequence decodes to the listed code and
  name, and that FlyKeyName / FlyKeyFromName round-trip. If the bindings script is found, also
  checks that its --dump table matches the TSV.
*///***********************************************************************************************
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "FlyTest.h"
#include "FlyKey.h"

#define COLS        8
#define SEQ_LINE_MAX 512
#define SEQ_MAX     32
#define ROWS_MAX    256
#define PATH_MAX_X  4096

typedef struct
{
  char      szName[32];
  char      szSeq[48];
  char      szSend[48];
  char      szTermKey[16];
  char      szBind[12];
  char      szLabel[40];
  char      szTmux[16];
  flyKey_t  code;
} sSeqRow_t;

static sSeqRow_t  m_aRows[ROWS_MAX];
static unsigned   m_nRows;
static char       m_szTablePath[PATH_MAX_X];
static char       m_szScriptPath[PATH_MAX_X];

static const char *FindExisting(const char *const *aPaths)
{
  unsigned i;
  for(i = 0; aPaths[i]; ++i)
  {
    FILE *fp;
    if(aPaths[i][0] == '\0')
      continue;
    fp = fopen(aPaths[i], "r");
    if(fp)
    {
      fclose(fp);
      return aPaths[i];
    }
  }
  return NULL;
}

static void DirOf(const char *szPath, char *szDir, unsigned size)
{
  const char *p = strrchr(szPath, '/');
  if(!p)
  {
    strncpy(szDir, ".", size - 1);
    szDir[size - 1] = '\0';
    return;
  }
  if((unsigned)(p - szPath) >= size)
    p = szPath + size - 1;
  memcpy(szDir, szPath, (size_t)(p - szPath));
  szDir[p - szPath] = '\0';
  if(szDir[0] == '\0')
  {
    szDir[0] = '/';
    szDir[1] = '\0';
  }
}

static int FindFiles(const char *szArgv0)
{
  char        szBin[512];
  char        szTry[PATH_MAX_X];
  const char *szEnv;
  const char *sz;
  const char *aTable[16];
  const char *aScript[16];
  unsigned    nt = 0, ns = 0;

  memset(m_szTablePath, 0, sizeof(m_szTablePath));
  memset(m_szScriptPath, 0, sizeof(m_szScriptPath));
  DirOf(szArgv0 ? szArgv0 : ".", szBin, sizeof(szBin));

  szEnv = getenv("FLYKEY_SEQUENCES");
  if(szEnv && szEnv[0])
    aTable[nt++] = szEnv;
  aTable[nt++] = "flykey_sequences.tsv";
  aTable[nt++] = "test/flykey_sequences.tsv";
  aTable[nt++] = "../test/flykey_sequences.tsv";
  aTable[nt++] = "../../mac/flykey_sequences.tsv";
  aTable[nt++] = "../mac/flykey_sequences.tsv";
  snprintf(szTry, sizeof(szTry), "%s/flykey_sequences.tsv", szBin);
  aTable[nt++] = szTry;
  aTable[nt] = NULL;
  sz = FindExisting(aTable);
  if(!sz)
    return 0;
  snprintf(m_szTablePath, sizeof(m_szTablePath), "%s", sz);

  szEnv = getenv("FLYKEY_BINDINGS_SH");
  if(szEnv && szEnv[0])
    aScript[ns++] = szEnv;
  aScript[ns++] = "../../mac/flykey_terminal_bindings.sh";
  aScript[ns++] = "../mac/flykey_terminal_bindings.sh";
  aScript[ns++] = "flykey_terminal_bindings.sh";
  snprintf(szTry, sizeof(szTry), "%s/../../mac/flykey_terminal_bindings.sh", szBin);
  /* szTry reused — need a stable buffer. Use m_szScriptPath as scratch only after table is set. */
  aScript[ns] = NULL;

  /* search list first (stable literals), then argv-relative */
  sz = FindExisting(aScript);
  if(sz)
    snprintf(m_szScriptPath, sizeof(m_szScriptPath), "%s", sz);
  else
  {
    char szRel[PATH_MAX_X];
    snprintf(szRel, sizeof(szRel), "%s/../../mac/flykey_terminal_bindings.sh", szBin);
    if(FindExisting((const char *[]){ szRel, NULL }))
      snprintf(m_szScriptPath, sizeof(m_szScriptPath), "%s", szRel);
  }
  return 1;
}

/* \033 or \e -> ESC, \r -> CR. Returns byte count, or -1 if overflow / bad escape. */
static int Unescape(const char *sz, uint8_t *aOut, unsigned max)
{
  unsigned n = 0;
  while(*sz)
  {
    uint8_t b;
    if(sz[0] == '\\' && sz[1] == '0' && sz[2] == '3' && sz[3] == '3')
    {
      b = 0x1b;
      sz += 4;
    }
    else if(sz[0] == '\\' && sz[1] == 'e')
    {
      b = 0x1b;
      sz += 2;
    }
    else if(sz[0] == '\\' && sz[1] == '\\')
    {
      b = '\\';
      sz += 2;
    }
    else if(sz[0] == '\\' && sz[1] == 'r')   // \r = CR (0x0D), e.g. Esc CR = Shift-Enter
    {
      b = '\r';
      sz += 2;
    }
    else if(sz[0] == '\\' && sz[1] == 'x' && isxdigit((unsigned char)sz[2]) &&
             isxdigit((unsigned char)sz[3]))   // \xNN = byte, e.g. \xc2\xb1 = Option-Shift-=
    {
      char szHex[3];
      szHex[0] = sz[2];
      szHex[1] = sz[3];
      szHex[2] = '\0';
      b = (uint8_t)strtoul(szHex, NULL, 16);
      sz += 4;
    }
    else if(sz[0] == '\\')
      return -1;
    else
    {
      b = (uint8_t)*sz++;
    }
    if(n >= max)
      return -1;
    aOut[n++] = b;
  }
  return (int)n;
}

static int SplitTabs(char *sz, char **a, int max)
{
  int n = 0;
  a[n++] = sz;
  while(*sz && n < max)
  {
    if(*sz == '\t')
    {
      *sz++ = '\0';
      a[n++] = sz;
      continue;
    }
    ++sz;
  }
  return n;
}

static int LoadTable(void)
{
  FILE     *fp;
  char      szLine[SEQ_LINE_MAX];
  unsigned  lineNo = 0;

  m_nRows = 0;
  fp = fopen(m_szTablePath, "r");
  if(!fp)
    return 0;
  while(fgets(szLine, sizeof(szLine), fp))
  {
    char    *p;
    char    *a[COLS];
    int      n;
    sSeqRow_t *pRow;

    ++lineNo;
    p = szLine + strlen(szLine);
    while(p > szLine && (p[-1] == '\n' || p[-1] == '\r'))
      *--p = '\0';
    if(szLine[0] == '\0' || szLine[0] == '#')
      continue;
    n = SplitTabs(szLine, a, COLS);
    if(n < 6)
    {
      fprintf(stderr, "%s:%u: expected at least 6 columns, got %d\n", m_szTablePath, lineNo, n);
      fclose(fp);
      return 0;
    }
    while(n < COLS)
      a[n++] = (char *)"";
    if(m_nRows >= ROWS_MAX)
    {
      fclose(fp);
      return 0;
    }
    pRow = &m_aRows[m_nRows];
    memset(pRow, 0, sizeof(*pRow));
    strncpy(pRow->szName,    a[0], sizeof(pRow->szName) - 1);
    pRow->code = (flyKey_t)atoi(a[1]);
    strncpy(pRow->szSeq,     a[2], sizeof(pRow->szSeq) - 1);
    strncpy(pRow->szSend,    (a[3][0] == '-' && a[3][1] == '\0') ? "" : a[3], sizeof(pRow->szSend) - 1);
    strncpy(pRow->szTermKey, (a[4][0] == '-' && a[4][1] == '\0') ? "" : a[4], sizeof(pRow->szTermKey) - 1);
    strncpy(pRow->szBind,    a[5], sizeof(pRow->szBind) - 1);
    strncpy(pRow->szLabel,   (a[6][0] == '-' && a[6][1] == '\0') ? "" : a[6], sizeof(pRow->szLabel) - 1);
    strncpy(pRow->szTmux,    (a[7][0] == '-' && a[7][1] == '\0') ? "" : a[7], sizeof(pRow->szTmux) - 1);
    ++m_nRows;
  }
  fclose(fp);
  return 1;
}

/*!------------------------------------------------------------------------------------------------
  Every sequence in the table decodes to the listed code, and FlyKeyName(code) is the listed name.
*///-----------------------------------------------------------------------------------------------
void FlyTestKeyDecodeTable(void)
{
  unsigned  i;
  unsigned  nFail = 0;

  FlyTestBegin();

  if(m_nRows == 0)
  {
    FlyTestPrintf("no rows loaded from %s\n", m_szTablePath);
    FlyTestFailed();
  }

  for(i = 0; i < m_nRows; ++i)
  {
    const sSeqRow_t *p = &m_aRows[i];
    uint8_t          aBytes[SEQ_MAX];
    int              n;
    flyKey_t         key;
    const char      *szName;

    n = Unescape(p->szSeq, aBytes, sizeof(aBytes));
    if(n <= 0)
    {
      FlyTestPrintf("row %u %s: bad seq '%s'\n", i + 1, p->szName, p->szSeq);
      ++nFail;
      continue;
    }
    key = FlyKeyDecodeSeq(aBytes, (unsigned)n);
    szName = FlyKeyName(key);
    if(key != p->code || strcmp(szName, p->szName) != 0)
    {
      FlyTestPrintf("FAIL %s %s -> got %u (%s), expected %u (%s)\n",
                    p->szName, p->szSeq, key, szName, p->code, p->szName);
      ++nFail;
    }
  }
  FlyTestPrintf("%u sequences, %u failed\n", m_nRows, nFail);
  if(nFail)
    FlyTestFailed();

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Each distinct (name, code) in the table round-trips through FlyKeyName / FlyKeyFromName.
*///-----------------------------------------------------------------------------------------------
void FlyTestKeyNameRoundTrip(void)
{
  unsigned  i, j;
  unsigned  nUnique = 0, nFail = 0;

  FlyTestBegin();

  for(i = 0; i < m_nRows; ++i)
  {
    const sSeqRow_t *p = &m_aRows[i];
    const char      *szName;
    flyKey_t         from;
    int              seen = 0;

    for(j = 0; j < i; ++j)
    {
      if(m_aRows[j].code == p->code && strcmp(m_aRows[j].szName, p->szName) == 0)
      {
        seen = 1;
        break;
      }
    }
    if(seen)
      continue;
    ++nUnique;
    szName = FlyKeyName(p->code);
    from = FlyKeyFromName(p->szName);
    if(strcmp(szName, p->szName) != 0 || from != p->code)
    {
      FlyTestPrintf("FAIL name/code %u '%s': Name()='%s' FromName()=%u\n",
                    p->code, p->szName, szName, from);
      ++nFail;
    }
  }
  FlyTestPrintf("%u unique keys, %u failed\n", nUnique, nFail);
  if(nFail)
    FlyTestFailed();

  FlyTestEnd();
}

static int WantBind(const sSeqRow_t *p, int fAll, int fXtermLr, char *szSend, unsigned size)
{
  if(p->szTermKey[0] == '\0')
    return 0;
  if(strcmp(p->szBind, "default") == 0)
    ;
  else if(fAll && strcmp(p->szBind, "all") == 0)
    ;
  else
    return 0;
  if(fXtermLr && p->szSend[0] && p->szSeq[0] && strcmp(p->szSend, p->szSeq) != 0)
    strncpy(szSend, p->szSeq, size - 1);
  else
    strncpy(szSend, p->szSend, size - 1);
  szSend[size - 1] = '\0';
  return 1;
}

static int CheckDump(int fAll, int fXtermLr, const char *szOpts)
{
  char   szCmd[PATH_MAX_X * 3];
  char   szLine[SEQ_LINE_MAX];
  FILE  *fp;
  int    nExp = 0, nGot = 0, nFail = 0, nMatch = 0;
  unsigned i;
  int    aSeen[ROWS_MAX];

  memset(aSeen, 0, sizeof(aSeen));
  /* FLYKEY_TEST lets the script run off macOS; --dump does not need PlistBuddy. */
  snprintf(szCmd, sizeof(szCmd), "FLYKEY_TEST=1 FLYKEY_SEQUENCES='%s' bash '%s' --dump%s",
           m_szTablePath, m_szScriptPath, szOpts);
  fp = popen(szCmd, "r");
  if(!fp)
  {
    FlyTestPrintf("popen failed: %s\n", szCmd);
    return -1;
  }
  while(fgets(szLine, sizeof(szLine), fp))
  {
    char  *key, *sval, *desc, *p;
    int    found = 0;

    p = szLine + strlen(szLine);
    while(p > szLine && (p[-1] == '\n' || p[-1] == '\r'))
      *--p = '\0';
    if(szLine[0] == '\0')
      continue;
    key = szLine;
    sval = strchr(key, '|');
    if(!sval)
      continue;
    *sval++ = '\0';
    desc = strchr(sval, '|');
    if(desc)
      *desc++ = '\0';
    ++nGot;
    for(i = 0; i < m_nRows; ++i)
    {
      char szSend[48];
      if(!WantBind(&m_aRows[i], fAll, fXtermLr, szSend, sizeof(szSend)))
        continue;
      if(strcmp(m_aRows[i].szTermKey, key) == 0)
      {
        found = 1;
        aSeen[i] = 1;
        if(strcmp(szSend, sval) != 0)
        {
          FlyTestPrintf("FAIL dump %s: script send '%s', table '%s'\n", key, sval, szSend);
          ++nFail;
        }
        else
          ++nMatch;
        break;
      }
    }
    if(!found)
    {
      FlyTestPrintf("FAIL dump extra key %s = %s\n", key, sval);
      ++nFail;
    }
  }
  pclose(fp);
  for(i = 0; i < m_nRows; ++i)
  {
    char szSend[48];
    if(!WantBind(&m_aRows[i], fAll, fXtermLr, szSend, sizeof(szSend)))
      continue;
    ++nExp;
    if(!aSeen[i])
    {
      FlyTestPrintf("FAIL dump missing %s (%s)\n", m_aRows[i].szTermKey, m_aRows[i].szName);
      ++nFail;
    }
  }
  FlyTestPrintf("script --dump%s: %d expected, %d printed, %d matched, %d failed\n",
                szOpts, nExp, nGot, nMatch, nFail);
  return nFail;
}

/*!------------------------------------------------------------------------------------------------
  The bindings script --dump (and --dump --all / --xterm-option-lr) matches the TSV.
*///-----------------------------------------------------------------------------------------------
void FlyTestKeyScriptTable(void)
{
  int nFail = 0;

  FlyTestBegin();

  if(m_szScriptPath[0] == '\0')
  {
    FlyTestPrintf("bindings script not found; set FLYKEY_BINDINGS_SH (skipped)\n");
    FlyTestSkipped();
  }
  nFail += CheckDump(0, 0, "");
  nFail += CheckDump(1, 0, " --all");
  nFail += CheckDump(0, 1, " --xterm-option-lr");
  if(nFail)
    FlyTestFailed();

  FlyTestEnd();
}

int main(int argc, const char *argv[])
{
  const char         szName[] = "test_keydecode";
  const sTestCase_t  aTestCases[] =
  {
    { "FlyTestKeyDecodeTable",    FlyTestKeyDecodeTable },
    { "FlyTestKeyNameRoundTrip",  FlyTestKeyNameRoundTrip },
    { "FlyTestKeyScriptTable",    FlyTestKeyScriptTable },
  };
  hTestSuite_t  hSuite;
  int           ret;

  if(!FindFiles(argv[0]) || !LoadTable())
  {
    fprintf(stderr, "test_keydecode: cannot load flykey_sequences.tsv "
                    "(run from test/ or set FLYKEY_SEQUENCES)\n");
    return TEST_EXIT_FAIL;
  }

  FlyTestInit(szName, argc, argv);
  hSuite = FlyTestNew(szName, NumElements(aTestCases), aTestCases);
  FlyTestRun(hSuite);
  ret = FlyTestSummary(hSuite);
  FlyTestFree(hSuite);
  return ret;
}
