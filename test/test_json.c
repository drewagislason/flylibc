/*!************************************************************************************************
  @ingroup flytest
  @file FlyTestJson.c

  Test cases for JSON subsystem

  Copyright 2022 Drew Gislason

  Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
  associated documentation files (the "Software"), to deal in the Software without restriction,
  including without limitation the rights to use, copy, modify, merge, publish, distribute,
  sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
  furnished to do so, subject to the following conditions:

  The above copyright notice and this permission notice shall be included in all copies or
  substantial portions of the Software.

  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
  NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
  NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
  DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

*///***********************************************************************************************
#include "Fly.h"
#include "FlyTest.h"
#include "FlyJson.h"
#include "FlyMem.h"

typedef struct
{
  long      number;
  bool_t    fBool;
  char     *sz;
} sTjcObj_t;

const char szJson2Simple[] = "{\"one\":1}";
const char szJson2SimplePretty[] = "{\n    \"one\": 1\n}";

const char szJson2Complex[] = {
  "{\"bool\":true,"
  "\"number\":5,"
  "\"string\":\"string\","
  "\"boolArray\":["
  "true,"
  "false,"
  "true"
  "],"
  "\"numberArray\":["
  "-1,"
  "2,"
  "3,"
  "2147483647"
  "],"
  "\"stringArray\":["
  "\"the quick brown fox jumped over the lazy dog's back\","
  "\"every good boy does fine\""
  "],"
  "\"emptyArray\":[],"
  "\"obj\":{"
  "\"one\":1,"
  "\"two\":true,"
  "\"three\":\"three\""
  "},"
  "\"objArray\":["
  "{"
  "\"a\":1,"
  "\"b\":true,"
  "\"c\":\"three\""
  "},"
  "{"
  "\"a\":4,"
  "\"b\":false,"
  "\"c\":\"six\""
  "}"
  "]"
  "}"
};

const char szJson2ComplexPretty[] = {
  "{\n"
  "    \"bool\": true,\n"
  "    \"number\": 5,\n"
  "    \"string\": \"string\",\n"
  "    \"boolArray\": [\n"
  "        true,\n"
  "        false,\n"
  "        true\n"
  "    ],\n"
  "    \"numberArray\": [\n"
  "        -1,\n"
  "        2,\n"
  "        3,\n"
  "        2147483647\n"
  "    ],\n"
  "    \"stringArray\": [\n"
  "        \"the quick brown fox jumped over the lazy dog's back\",\n"
  "        \"every good boy does fine\"\n"
  "    ],\n"
  "    \"emptyArray\": [],\n"
  "    \"obj\": {\n"
  "        \"one\": 1,\n"
  "        \"two\": true,\n"
  "        \"three\": \"three\"\n"
  "    },\n"
  "    \"objArray\": [\n"
  "        {\n"
  "            \"a\": 1,\n"
  "            \"b\": true,\n"
  "            \"c\": \"three\"\n"
  "        },\n"
  "        {\n"
  "            \"a\": 4,\n"
  "            \"b\": false,\n"
  "            \"c\": \"six\"\n"
  "        }\n"
  "    ]\n"
  "}"
};

// more complex: array-of-arrays (the former FlyJsonPutBegin comma bug), mixed
// arrays/objects, empty array/object, bool, null, integers and UTF-8
const char szJson3Complex[] = {
  "{\"name\":\"flylibc\","
  "\"emptyArray\":[],"
  "\"emptyObj\":{},"
  "\"active\":true,"
  "\"nothing\":null,"
  "\"count\":-7,"
  "\"utf8\":\"\xe6\xb7\xb1\xe3\x81\x84 caf\xc3\xa9\","
  "\"\xe6\xb7\xb1\xe3\x81\x84\":\"utf-8 key\","
  "\"matrix\":[[1,2],[3],[],[4,5,6]],"
  "\"nested\":{"
  "\"inner\":{"
  "\"grid\":[[10],[20,21]]"
  "},"
  "\"ok\":true"
  "},"
  "\"mixed\":["
  "{\"a\":1},"
  "[true,null,\"x\"],"
  "{\"b\":[[2,3],{\"c\":4}]},"
  "[]"
  "]"
  "}"
};

const char szJson3ComplexPretty[] = {
  "{\n"
  "    \"name\": \"flylibc\",\n"
  "    \"emptyArray\": [],\n"
  "    \"emptyObj\": {},\n"
  "    \"active\": true,\n"
  "    \"nothing\": null,\n"
  "    \"count\": -7,\n"
  "    \"utf8\": \"\xe6\xb7\xb1\xe3\x81\x84 caf\xc3\xa9\",\n"
  "    \"\xe6\xb7\xb1\xe3\x81\x84\": \"utf-8 key\",\n"
  "    \"matrix\": [\n"
  "        [\n"
  "            1,\n"
  "            2\n"
  "        ],\n"
  "        [\n"
  "            3\n"
  "        ],\n"
  "        [],\n"
  "        [\n"
  "            4,\n"
  "            5,\n"
  "            6\n"
  "        ]\n"
  "    ],\n"
  "    \"nested\": {\n"
  "        \"inner\": {\n"
  "            \"grid\": [\n"
  "                [\n"
  "                    10\n"
  "                ],\n"
  "                [\n"
  "                    20,\n"
  "                    21\n"
  "                ]\n"
  "            ]\n"
  "        },\n"
  "        \"ok\": true\n"
  "    },\n"
  "    \"mixed\": [\n"
  "        {\n"
  "            \"a\": 1\n"
  "        },\n"
  "        [\n"
  "            true,\n"
  "            null,\n"
  "            \"x\"\n"
  "        ],\n"
  "        {\n"
  "            \"b\": [\n"
  "                [\n"
  "                    2,\n"
  "                    3\n"
  "                ],\n"
  "                {\n"
  "                    \"c\": 4\n"
  "                }\n"
  "            ]\n"
  "        },\n"
  "        []\n"
  "    ]\n"
  "}"
};

const char szJsonArrOfArr[] = "[[1,2],[3]]";
const char szJsonArrOfArrPretty[] = {
  "[\n"
  "    [\n"
  "        1,\n"
  "        2\n"
  "    ],\n"
  "    [\n"
  "        3\n"
  "    ]\n"
  "]"
};
const char szJsonObjArrOfArr[] = "{\"a\":[[1],[2]]}";
const char szJsonObjArrOfArrPretty[] = {
  "{\n"
  "    \"a\": [\n"
  "        [\n"
  "            1\n"
  "        ],\n"
  "        [\n"
  "            2\n"
  "        ]\n"
  "    ]\n"
  "}"
};



/*-------------------------------------------------------------------------------------------------
  Helper to TestJsonGetComplex()
-------------------------------------------------------------------------------------------------*/
bool_t TjObjCmp(const char *szObj, const sTjcObj_t *pObj)
{
  bool_t          fWorked = TRUE;
  size_t          count;
  size_t          i;
  flyJsonType_t   type;
  const char     *szKey;
  const char     *szValue;

  count = FlyJsonGetCount(szObj);
  if(count != 3)
    fWorked = FALSE;
  for(i = 0; fWorked && i < count; ++i)
  {
    szKey = FlyJsonGetKey(szObj, i);
    if(!szKey)
      fWorked = FALSE;
    else
    {
      szValue = FlyJsonGetValuePtr(szKey, &type);

      if(FlyJsonStrCmp("a", szKey) == 0)
      {
        if(type != FLYJSON_NUMBER || FlyJsonGetNumber(szValue) != pObj->number)
          fWorked = FALSE;
      }

      else if(FlyJsonStrCmp("b", szKey) == 0)
      {
        if(type != FLYJSON_BOOL || FlyJsonGetBool(szValue) != pObj->fBool)
          fWorked = FALSE;
      }

      else if(FlyJsonStrCmp("c", szKey) == 0)
      {
        if(type != FLYJSON_STRING || FlyJsonStrCmp(pObj->sz, szValue) != 0)
          fWorked = FALSE;
      }

      else
        fWorked = FALSE;
    }
  }

  return fWorked;
}

/*-------------------------------------------------------------------------------------------------
  Print out failure with diagnostics
-------------------------------------------------------------------------------------------------*/
void TjLogFailed(size_t len, const char *sz, size_t expLen, const char *szExp)
{
  FlyTestPrintf("Failed, got len %zu:\n%s\n, expected len %zu:\n%s\n", len, sz, expLen, szExp);
}

/*-------------------------------------------------------------------------------------------------
  Helper to TestJsonPutComplex()
-------------------------------------------------------------------------------------------------*/
size_t TjPutComplex(char *sz, size_t maxSize, bool_t fPretty)
{
  hFlyJson_t  hJson         = NULL;
  size_t      len           = 0;
  unsigned    i;
  bool_t      fBool         = TRUE;
  long        number        = 5;
  char        szString[]    = "string";
  bool_t      boolArray[]   = { TRUE, FALSE, TRUE };
  long        numberArray[] = { -1, 2, 3, INT32_MAX };
  char       *stringArray[] = {
                "the quick brown fox jumped over the lazy dog's back",
                "every good boy does fine" };
  long        one           = 1;
  bool_t      fTwo          = TRUE;
  char        szThree[]     = "three";
  sTjcObj_t   aObj[]        = {{1, TRUE, "three"}, {4, FALSE, "six"}};

  hJson = FlyJsonNew(sz, maxSize, fPretty);
  if(FlyJsonIsHandle(hJson))
  {
    len += FlyJsonPutBegin(hJson, FLYJSON_OBJ);
    len += FlyJsonPut(hJson, "bool", FLYJSON_BOOL, &fBool);
    len += FlyJsonPut(hJson, "number", FLYJSON_NUMBER, &number);
    len += FlyJsonPut(hJson, "string", FLYJSON_STRING, szString);
    len += FlyJsonPut(hJson, "boolArray", FLYJSON_ARRAY, NULL);
    for(i=0; i < NumElements(boolArray); ++i)
      len += FlyJsonPutScalar(hJson, FLYJSON_BOOL, &boolArray[i]);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPut(hJson, "numberArray", FLYJSON_ARRAY, NULL);
    for(i=0; i < NumElements(numberArray); ++i)
      len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &numberArray[i]);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPut(hJson, "stringArray", FLYJSON_ARRAY, NULL);
    for(i=0; i < NumElements(stringArray); ++i)
      len += FlyJsonPutScalar(hJson, FLYJSON_STRING, stringArray[i]);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPut(hJson, "emptyArray", FLYJSON_ARRAY, NULL);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPut(hJson, "obj",   FLYJSON_OBJ,    NULL);
    len += FlyJsonPut(hJson, "one",   FLYJSON_NUMBER, &one);
    len += FlyJsonPut(hJson, "two",   FLYJSON_BOOL,   &fTwo);
    len += FlyJsonPut(hJson, "three", FLYJSON_STRING, szThree);
    len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);
    len += FlyJsonPut(hJson, "objArray", FLYJSON_ARRAY, NULL);
    for(i=0; i < NumElements(aObj); ++i)
    {
      len += FlyJsonPutBegin(hJson, FLYJSON_OBJ);
      len += FlyJsonPut(hJson, "a", FLYJSON_NUMBER, &aObj[i].number);
      len += FlyJsonPut(hJson, "b", FLYJSON_BOOL,   &aObj[i].fBool);
      len += FlyJsonPut(hJson, "c", FLYJSON_STRING,  aObj[i].sz);
      len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);
    }
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);

    FlyJsonFree(hJson);
  }

  return len;
}

/*!------------------------------------------------------------------------------------------------
  Tests FlyJsonPut() function simply

  @ingroup    ned_test
  @returns    none
*///-----------------------------------------------------------------------------------------------
void TcJsonPutSimple(void)
{
  hFlyJson_t  hJson   = NULL;
  size_t      len     = 0;
  long        number  = 1;
  char        szJson[sizeof(szJson2SimplePretty)];

  FlyTestBegin();

  // test compact version
  hJson = FlyJsonNew(szJson, sizeof(szJson), FALSE);
  if(!FlyJsonIsHandle(hJson))
    FlyTestFailed();
  len = 0;
  len += FlyJsonPutBegin(hJson, FLYJSON_OBJ);
  len += FlyJsonPut(hJson, "one", FLYJSON_NUMBER, &number);
  len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);
  if(len != strlen(szJson2Simple))
  {
    TjLogFailed(len, szJson, strlen(szJson2Simple), szJson2Simple);
    FlyTestFailed();
  }
  if(strcmp(szJson, szJson2Simple) != 0)
  {
    TjLogFailed(len, szJson, strlen(szJson2Simple), szJson2Simple);
    FlyTestFailed();
  }
  FlyJsonFree(hJson);

  // test pretty version
  hJson = FlyJsonNew(szJson, sizeof(szJson), TRUE);
  if(!FlyJsonIsHandle(hJson))
    FlyTestFailed();
  len = 0;
  len += FlyJsonPutBegin(hJson, FLYJSON_OBJ);
  len += FlyJsonPut(hJson, "one", FLYJSON_NUMBER, &number);
  len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);
  if(len != strlen(szJson2SimplePretty))
  {
    TjLogFailed(len, szJson, strlen(szJson2SimplePretty), szJson2SimplePretty);
    FlyTestFailed();
  }
  if(strcmp(szJson, szJson2SimplePretty) != 0)
  {
    TjLogFailed(len, szJson, strlen(szJson2SimplePretty), szJson2SimplePretty);
    FlyTestFailed();
  }
  FlyJsonFree(hJson);

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Tests FlyJsonPut() function with example of each type and nesting

  @ingroup    ned_test
  @returns    none
*///-----------------------------------------------------------------------------------------------
void TcJsonPutComplex(void)
{
  size_t      len     = 0;
  size_t      len2    = 0;
  char       *szJson  = NULL;

  FlyTestBegin();

  // test compact version
  len = TjPutComplex(NULL, 0, FALSE);
  if(len != strlen(szJson2Complex))
  {
    TjLogFailed(len, "", strlen(szJson2Complex), szJson2Complex);
    FlyTestFailed();
  }
  szJson = FlyAlloc(len + 1);
  if(!szJson)
    FlyTestFailed();
  len2 = TjPutComplex(szJson, len + 1, FALSE);
  if(len2 != len || strcmp(szJson, szJson2Complex) != 0)
  {
    TjLogFailed(len, szJson, strlen(szJson2Complex), szJson2Complex);
    FlyTestFailed();
  }
  FlyFree(szJson);
  szJson = NULL;

  // test pretty version
  len = TjPutComplex(NULL, 0, TRUE);
  if(len != strlen(szJson2ComplexPretty))
  {
    TjLogFailed(len, "", strlen(szJson2ComplexPretty), szJson2ComplexPretty);
    FlyTestFailed();
  }
  szJson = FlyAlloc(len + 1);
  if(!szJson)
    FlyTestFailed();
  len2 = TjPutComplex(szJson, len + 1, TRUE);
  if(len2 != len || strcmp(szJson, szJson2ComplexPretty) != 0)
  {
    TjLogFailed(len, szJson, strlen(szJson2ComplexPretty), szJson2ComplexPretty);
    FlyTestFailed();
  }
  FlyFree(szJson);

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Get a simple JSON file

  @ingroup    ned_test
  @returns    none
*///-----------------------------------------------------------------------------------------------
void TcJsonGetSimple(void)
{
  const char         *szValue;
  const char         *szKey;
  const char         *szObj;
  flyJsonType_t       type      = FLYJSON_INVALID;
  const char          szOne[]   = "one";

  FlyTestBegin();

  // verify we can get the number
  szObj = FlyJsonGetObj(szJson2SimplePretty);
  if(!szObj || FlyJsonGetCount(szObj) != 1)
    FlyTestFailed();
  szKey = FlyJsonGetKey(szObj, 0);
  if(!szKey || FlyJsonStrCmp(szOne, szKey) != 0)
    FlyTestFailed();
  szValue = FlyJsonGetValuePtr(szKey, &type);
  if(FlyTestVerbose())
    FlyTestPrintf("szJson2SimplePretty %p, szValue %p, type %u\n", szJson2SimplePretty, szValue, type);
  if(!szValue)
    FlyTestFailed();
  if(type != FLYJSON_NUMBER)
    FlyTestFailed();
  if(FlyJsonGetNumber(szValue) != 1)
    FlyTestFailed();

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Get a complex JSON file object

  @ingroup    ned_test
  @returns    none
*///-----------------------------------------------------------------------------------------------
void TcJsonGetComplex(void)
{
  bool_t          fBool         = TRUE;
  long            number        = 5;
  char            szString[]    = "string";
  bool_t          boolArray[]   = { TRUE, FALSE, TRUE };
  long            numberArray[] = { -1, 2, 3, INT32_MAX };
  char           *stringArray[] = {
                    "the quick brown fox jumped over the lazy dog's back",
                    "every good boy does fine" };
  long            one           = 1;
  bool_t          fTwo          = TRUE;
  char            szThree[]     = "three";
  sTjcObj_t       aObj[]        = {{1, TRUE, "three"}, {4, FALSE, "six"}};
  size_t          i, j;
  size_t          count;
  size_t          count2;
  const char     *szKey;
  const char     *szObj;
  const char     *szValue;
  const char     *szArray;
  flyJsonType_t   type;
  const char     *aszKeys[] = { "bool", "number", "string", "boolArray", "numberArray",
                                "stringArray", "emptyArray", "obj", "objArray" };
  char            szTmp[20];

  FlyTestBegin();

  szObj = FlyJsonGetObj(szJson2ComplexPretty);
  if(!szObj)
    FlyTestFailed();
  count = FlyJsonGetCount(szObj);
  if(FlyTestVerbose())
    FlyTestPrintf("count = %zu\n", count);
  if(count != NumElements(aszKeys))
    FlyTestFailed();
  for(i = 0; i < count; ++i)
  {
    szKey = FlyJsonGetKey(szObj, i);
    if(!szKey)
      FlyTestFailed();
    szValue = FlyJsonGetValuePtr(szKey, &type);

    // verify key
    if(FlyTestVerbose())
      FlyTestPrintf("  [%zu] key=%.16s value=%.8s, type %u\n", i, szKey, szValue, type);
    if(FlyJsonStrCmp(aszKeys[i], szKey) != 0)
    {
      FlyJsonStrNCpy(szTmp, szKey, sizeof(szTmp) - 1);
      szTmp[sizeof(szTmp) - 1] = '\0';
      FlyTestPrintf("Bad key \"%s\", expected \"%s\"\n", szTmp, aszKeys[i]);
      FlyTestFailed();
    }

    if(FlyJsonStrCmp("bool", szKey) == 0)
    {
      if(!szValue || type != FLYJSON_BOOL)
        FlyTestFailed();
      if(FlyJsonGetBool(szValue) != fBool)
        FlyTestFailed();
    }

    else if(FlyJsonStrCmp("number", szKey) == 0)
    {
      if(!szValue || type != FLYJSON_NUMBER)
        FlyTestFailed();
      if(FlyJsonGetNumber(szValue) != number)
        FlyTestFailed();
    }

    else if(FlyJsonStrCmp("string", szKey) == 0)
    {
      if(!szValue || type != FLYJSON_STRING)
        FlyTestFailed();
      if(FlyJsonStrCmp(szString, szValue) != 0)
        FlyTestFailed();
    }

    else if(FlyJsonStrCmp("boolArray", szKey) == 0)
    {
      if(!szValue || type != FLYJSON_ARRAY)
        FlyTestFailed();
      szArray = szValue;
      count2 = FlyJsonGetCount(szArray);
      for(j = 0; j < count2; ++j)
      {
        szValue = FlyJsonGetScalar(szArray, j, &type);
        if(type != FLYJSON_BOOL || !szValue || FlyJsonGetBool(szValue) != boolArray[j])
        {
          FlyTestPrintf("  [%zu], szValue=%.6s, got %u, expected %u, got type %u, expected %u\n", 
            j, szValue, FlyJsonGetBool(szValue), boolArray[j], type, FLYJSON_BOOL);
          FlyTestFailed();
        }
      }
    }

    else if(FlyJsonStrCmp("numberArray", szKey) == 0)
    {
      if(!szValue || type != FLYJSON_ARRAY)
        FlyTestFailed();
      szArray = szValue;
      count2 = FlyJsonGetCount(szArray);
      for(j = 0; j < count2; ++j)
      {
        szValue = FlyJsonGetScalar(szArray, j, &type);
        if(type != FLYJSON_NUMBER || !szValue || FlyJsonGetNumber(szValue) != numberArray[j])
          FlyTestFailed();
      }
    }

    else if(FlyJsonStrCmp("stringArray", szKey) == 0)
    {
      if(!szValue || type != FLYJSON_ARRAY)
        FlyTestFailed();
      szArray = szValue;
      for(j = 0; j < FlyJsonGetCount(szArray); ++j)
      {
        szValue = FlyJsonGetScalar(szArray, j, &type);
        if(type != FLYJSON_STRING || !szValue || FlyJsonStrCmp(stringArray[j], szValue) != 0)
          FlyTestFailed();
      }
    }

    else if(FlyJsonStrCmp("emptyArray", szKey) == 0)
    {
      szArray = szValue;
      if(FlyJsonGetCount(szArray) != 0)
        FlyTestFailed();
    }

    else if(FlyJsonStrCmp("obj", szKey) == 0)
    {
      if(!szValue || type != FLYJSON_OBJ)
        FlyTestFailed();
      szArray = szValue;
      if(FlyJsonGetCount(szArray) != 3)
        FlyTestFailed();
      szKey = FlyJsonGetKey(szArray, 0);
      szValue = FlyJsonGetValuePtr(szKey, &type);
      if(type != FLYJSON_NUMBER || !szValue || FlyJsonGetNumber(szValue) != one)
        FlyTestFailed();
      szKey = FlyJsonGetKey(szArray, 1);
      szValue = FlyJsonGetValuePtr(szKey, &type);
      if(type != FLYJSON_BOOL || !szValue || FlyJsonGetBool(szValue) != fTwo)
        FlyTestFailed();
      szKey = FlyJsonGetKey(szArray, 2);
      szValue = FlyJsonGetValuePtr(szKey, &type);
      if(type != FLYJSON_STRING || !szValue || FlyJsonStrCmp(szThree, szValue) != 0)
        FlyTestFailed();
    }

    else if(FlyJsonStrCmp("objArray", szKey) == 0)
    {
      if(!szValue || type != FLYJSON_ARRAY)
        FlyTestFailed();
      szArray = szValue;
      count2 = FlyJsonGetCount(szArray);
      if(count2 != 2)
        FlyTestFailed();
      for(j = 0; j < count2; ++j)
      {
        szValue = FlyJsonGetScalar(szArray, j, &type);
        if(type != FLYJSON_OBJ || !szValue)
          FlyTestFailed();
        if(!TjObjCmp(szValue, &aObj[j]))
          FlyTestFailed();
      }
    }

    else
    {
      FlyTestFailed();
    }
  }

  FlyTestEnd();
}


/*-------------------------------------------------------------------------------------------------
  Encode the more complex example. Includes array-of-arrays (former PutBegin bug).
-------------------------------------------------------------------------------------------------*/
size_t TjPutMoreComplex(char *sz, size_t maxSize, bool_t fPretty)
{
  hFlyJson_t  hJson     = NULL;
  size_t      len       = 0;
  char        szName[]  = "flylibc";
  bool_t      fActive   = TRUE;
  long        count     = -7;
  char        szUtf8[]  = "\xe6\xb7\xb1\xe3\x81\x84 caf\xc3\xa9";
  char        szKey[]   = "\xe6\xb7\xb1\xe3\x81\x84";
  char        szKeyVal[] = "utf-8 key";
  long        n;
  bool_t      fTrue     = TRUE;
  char        szX[]     = "x";
  unsigned    i;
  long        aFirst[]  = { 1, 2 };
  long        aThird[]  = { 4, 5, 6 };
  long        aGrid2[]  = { 20, 21 };

  hJson = FlyJsonNew(sz, maxSize, fPretty);
  if(FlyJsonIsHandle(hJson))
  {
    len += FlyJsonPutBegin(hJson, FLYJSON_OBJ);
    len += FlyJsonPut(hJson, "name", FLYJSON_STRING, szName);
    len += FlyJsonPut(hJson, "emptyArray", FLYJSON_ARRAY, NULL);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPut(hJson, "emptyObj", FLYJSON_OBJ, NULL);
    len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);
    len += FlyJsonPut(hJson, "active", FLYJSON_BOOL, &fActive);
    len += FlyJsonPut(hJson, "nothing", FLYJSON_NULL, NULL);
    len += FlyJsonPut(hJson, "count", FLYJSON_NUMBER, &count);
    len += FlyJsonPut(hJson, "utf8", FLYJSON_STRING, szUtf8);
    len += FlyJsonPut(hJson, szKey, FLYJSON_STRING, szKeyVal);

    len += FlyJsonPut(hJson, "matrix", FLYJSON_ARRAY, NULL);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    for(i = 0; i < NumElements(aFirst); ++i)
      len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &aFirst[i]);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    n = 3;
    len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &n);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    for(i = 0; i < NumElements(aThird); ++i)
      len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &aThird[i]);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);

    len += FlyJsonPut(hJson, "nested", FLYJSON_OBJ, NULL);
    len += FlyJsonPut(hJson, "inner", FLYJSON_OBJ, NULL);
    len += FlyJsonPut(hJson, "grid", FLYJSON_ARRAY, NULL);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    n = 10;
    len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &n);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    for(i = 0; i < NumElements(aGrid2); ++i)
      len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &aGrid2[i]);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);
    len += FlyJsonPut(hJson, "ok", FLYJSON_BOOL, &fTrue);
    len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);

    len += FlyJsonPut(hJson, "mixed", FLYJSON_ARRAY, NULL);
    len += FlyJsonPutBegin(hJson, FLYJSON_OBJ);
    n = 1;
    len += FlyJsonPut(hJson, "a", FLYJSON_NUMBER, &n);
    len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutScalar(hJson, FLYJSON_BOOL, &fTrue);
    len += FlyJsonPutScalar(hJson, FLYJSON_NULL, NULL);
    len += FlyJsonPutScalar(hJson, FLYJSON_STRING, szX);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutBegin(hJson, FLYJSON_OBJ);
    len += FlyJsonPut(hJson, "b", FLYJSON_ARRAY, NULL);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    n = 2;
    len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &n);
    n = 3;
    len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &n);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutBegin(hJson, FLYJSON_OBJ);
    n = 4;
    len += FlyJsonPut(hJson, "c", FLYJSON_NUMBER, &n);
    len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);

    len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);
    FlyJsonFree(hJson);
  }

  return len;
}

/*-------------------------------------------------------------------------------------------------
  [[1,2],[3]]  -- the minimal form of the former PutBegin array-in-array bug
-------------------------------------------------------------------------------------------------*/
size_t TjPutArrOfArr(char *sz, size_t maxSize, bool_t fPretty)
{
  hFlyJson_t  hJson = NULL;
  size_t      len   = 0;
  long        n;

  hJson = FlyJsonNew(sz, maxSize, fPretty);
  if(FlyJsonIsHandle(hJson))
  {
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    n = 1;
    len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &n);
    n = 2;
    len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &n);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    n = 3;
    len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &n);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    FlyJsonFree(hJson);
  }
  return len;
}

/*-------------------------------------------------------------------------------------------------
  {"a":[[1],[2]]}
-------------------------------------------------------------------------------------------------*/
size_t TjPutObjArrOfArr(char *sz, size_t maxSize, bool_t fPretty)
{
  hFlyJson_t  hJson = NULL;
  size_t      len   = 0;
  long        n;

  hJson = FlyJsonNew(sz, maxSize, fPretty);
  if(FlyJsonIsHandle(hJson))
  {
    len += FlyJsonPutBegin(hJson, FLYJSON_OBJ);
    len += FlyJsonPut(hJson, "a", FLYJSON_ARRAY, NULL);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    n = 1;
    len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &n);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutBegin(hJson, FLYJSON_ARRAY);
    n = 2;
    len += FlyJsonPutScalar(hJson, FLYJSON_NUMBER, &n);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutEnd(hJson, FLYJSON_ARRAY);
    len += FlyJsonPutEnd(hJson, FLYJSON_OBJ);
    FlyJsonFree(hJson);
  }
  return len;
}

/*-------------------------------------------------------------------------------------------------
  Walk the more complex example with FlyJson getters. Returns TRUE if it matches.
-------------------------------------------------------------------------------------------------*/
bool_t TjGetMoreComplex(const char *szJson)
{
  const char     *szObj;
  const char     *szKey;
  const char     *szValue;
  const char     *szArray;
  const char     *szInner;
  const char     *szRow;
  const char     *szMixed;
  flyJsonType_t   type;
  size_t          i;
  const char     *aszKeys[] = { "name", "emptyArray", "emptyObj", "active", "nothing",
                                "count", "utf8", "\xe6\xb7\xb1\xe3\x81\x84", "matrix",
                                "nested", "mixed" };

  szObj = FlyJsonGetObj(szJson);
  if(!szObj || FlyJsonGetCount(szObj) != NumElements(aszKeys))
    return FALSE;

  for(i = 0; i < NumElements(aszKeys); ++i)
  {
    szKey = FlyJsonGetKey(szObj, i);
    if(!szKey || FlyJsonStrCmp(aszKeys[i], szKey) != 0)
      return FALSE;
    szValue = FlyJsonGetValuePtr(szKey, &type);
    if(!szValue)
      return FALSE;

    if(i == 0)
    {
      if(type != FLYJSON_STRING || FlyJsonStrCmp("flylibc", szValue) != 0)
        return FALSE;
    }
    else if(i == 1)
    {
      if(type != FLYJSON_ARRAY || FlyJsonGetCount(szValue) != 0)
        return FALSE;
    }
    else if(i == 2)
    {
      if(type != FLYJSON_OBJ || FlyJsonGetCount(szValue) != 0)
        return FALSE;
    }
    else if(i == 3)
    {
      if(type != FLYJSON_BOOL || FlyJsonGetBool(szValue) != TRUE)
        return FALSE;
    }
    else if(i == 4)
    {
      if(type != FLYJSON_NULL)
        return FALSE;
    }
    else if(i == 5)
    {
      if(type != FLYJSON_NUMBER || FlyJsonGetNumber(szValue) != -7)
        return FALSE;
    }
    else if(i == 6)
    {
      if(type != FLYJSON_STRING || FlyJsonStrCmp("\xe6\xb7\xb1\xe3\x81\x84 caf\xc3\xa9", szValue) != 0)
        return FALSE;
    }
    else if(i == 7)
    {
      if(type != FLYJSON_STRING || FlyJsonStrCmp("utf-8 key", szValue) != 0)
        return FALSE;
    }
    else if(i == 8)
    {
      if(type != FLYJSON_ARRAY || FlyJsonGetCount(szValue) != 4)
        return FALSE;
      szArray = szValue;
      szRow = FlyJsonGetScalar(szArray, 0, &type);
      if(!szRow || type != FLYJSON_ARRAY || FlyJsonGetCount(szRow) != 2)
        return FALSE;
      if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 0, &type)) != 1 || type != FLYJSON_NUMBER)
        return FALSE;
      if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 1, &type)) != 2)
        return FALSE;
      szRow = FlyJsonGetScalar(szArray, 1, &type);
      if(!szRow || type != FLYJSON_ARRAY || FlyJsonGetCount(szRow) != 1)
        return FALSE;
      if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 0, &type)) != 3)
        return FALSE;
      szRow = FlyJsonGetScalar(szArray, 2, &type);
      if(!szRow || type != FLYJSON_ARRAY || FlyJsonGetCount(szRow) != 0)
        return FALSE;
      szRow = FlyJsonGetScalar(szArray, 3, &type);
      if(!szRow || type != FLYJSON_ARRAY || FlyJsonGetCount(szRow) != 3)
        return FALSE;
      if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 0, &type)) != 4)
        return FALSE;
      if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 1, &type)) != 5)
        return FALSE;
      if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 2, &type)) != 6)
        return FALSE;
    }
    else if(i == 9)
    {
      if(type != FLYJSON_OBJ || FlyJsonGetCount(szValue) != 2)
        return FALSE;
      szKey = FlyJsonGetKey(szValue, 0);
      szInner = FlyJsonGetValuePtr(szKey, &type);
      if(!szInner || FlyJsonStrCmp("inner", szKey) != 0 || type != FLYJSON_OBJ)
        return FALSE;
      szKey = FlyJsonGetKey(szInner, 0);
      szArray = FlyJsonGetValuePtr(szKey, &type);
      if(!szArray || FlyJsonStrCmp("grid", szKey) != 0 || type != FLYJSON_ARRAY)
        return FALSE;
      if(FlyJsonGetCount(szArray) != 2)
        return FALSE;
      szRow = FlyJsonGetScalar(szArray, 0, &type);
      if(!szRow || type != FLYJSON_ARRAY || FlyJsonGetCount(szRow) != 1)
        return FALSE;
      if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 0, &type)) != 10)
        return FALSE;
      szRow = FlyJsonGetScalar(szArray, 1, &type);
      if(!szRow || type != FLYJSON_ARRAY || FlyJsonGetCount(szRow) != 2)
        return FALSE;
      if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 0, &type)) != 20)
        return FALSE;
      if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 1, &type)) != 21)
        return FALSE;
      szKey = FlyJsonGetKey(szValue, 1);
      szInner = FlyJsonGetValuePtr(szKey, &type);
      if(!szInner || FlyJsonStrCmp("ok", szKey) != 0 || type != FLYJSON_BOOL)
        return FALSE;
      if(FlyJsonGetBool(szInner) != TRUE)
        return FALSE;
    }
    else if(i == 10)
    {
      if(type != FLYJSON_ARRAY || FlyJsonGetCount(szValue) != 4)
        return FALSE;
      szMixed = szValue;
      szInner = FlyJsonGetScalar(szMixed, 0, &type);
      if(!szInner || type != FLYJSON_OBJ || FlyJsonGetCount(szInner) != 1)
        return FALSE;
      szKey = FlyJsonGetKey(szInner, 0);
      szInner = FlyJsonGetValuePtr(szKey, &type);
      if(!szInner || FlyJsonStrCmp("a", szKey) != 0 || FlyJsonGetNumber(szInner) != 1)
        return FALSE;

      szRow = FlyJsonGetScalar(szMixed, 1, &type);
      if(!szRow || type != FLYJSON_ARRAY || FlyJsonGetCount(szRow) != 3)
        return FALSE;
      if(!FlyJsonGetBool(FlyJsonGetScalar(szRow, 0, &type)) || type != FLYJSON_BOOL)
        return FALSE;
      FlyJsonGetScalar(szRow, 1, &type);
      if(type != FLYJSON_NULL)
        return FALSE;
      if(FlyJsonStrCmp("x", FlyJsonGetScalar(szRow, 2, &type)) != 0 || type != FLYJSON_STRING)
        return FALSE;

      szInner = FlyJsonGetScalar(szMixed, 2, &type);
      if(!szInner || type != FLYJSON_OBJ)
        return FALSE;
      szKey = FlyJsonGetKey(szInner, 0);
      szArray = FlyJsonGetValuePtr(szKey, &type);
      if(!szArray || FlyJsonStrCmp("b", szKey) != 0 || type != FLYJSON_ARRAY)
        return FALSE;
      if(FlyJsonGetCount(szArray) != 2)
        return FALSE;
      szRow = FlyJsonGetScalar(szArray, 0, &type);
      if(!szRow || type != FLYJSON_ARRAY || FlyJsonGetCount(szRow) != 2)
        return FALSE;
      if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 0, &type)) != 2)
        return FALSE;
      if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 1, &type)) != 3)
        return FALSE;
      szRow = FlyJsonGetScalar(szArray, 1, &type);
      if(!szRow || type != FLYJSON_OBJ)
        return FALSE;
      szKey = FlyJsonGetKey(szRow, 0);
      szValue = FlyJsonGetValuePtr(szKey, &type);
      if(!szValue || FlyJsonStrCmp("c", szKey) != 0 || FlyJsonGetNumber(szValue) != 4)
        return FALSE;

      szRow = FlyJsonGetScalar(szMixed, 3, &type);
      if(!szRow || type != FLYJSON_ARRAY || FlyJsonGetCount(szRow) != 0)
        return FALSE;
    }
  }

  return TRUE;
}

/*!------------------------------------------------------------------------------------------------
  Encode a more complex document, including array-of-arrays (the former PutBegin bug).

  @ingroup    ned_test
  @returns    none
*///-----------------------------------------------------------------------------------------------
void TcJsonPutMoreComplex(void)
{
  size_t      len     = 0;
  size_t      len2    = 0;
  char       *szJson  = NULL;
  char        szSmall[256];

  FlyTestBegin();

  // the minimal cases that failed before the FlyJsonPutBegin array-in-array fix
  len = TjPutArrOfArr(szSmall, sizeof(szSmall), FALSE);
  if(len != strlen(szJsonArrOfArr) || strcmp(szSmall, szJsonArrOfArr) != 0)
  {
    TjLogFailed(len, szSmall, strlen(szJsonArrOfArr), szJsonArrOfArr);
    FlyTestFailed();
  }
  len = TjPutArrOfArr(szSmall, sizeof(szSmall), TRUE);
  if(len != strlen(szJsonArrOfArrPretty) || strcmp(szSmall, szJsonArrOfArrPretty) != 0)
  {
    TjLogFailed(len, szSmall, strlen(szJsonArrOfArrPretty), szJsonArrOfArrPretty);
    FlyTestFailed();
  }
  len = TjPutObjArrOfArr(szSmall, sizeof(szSmall), FALSE);
  if(len != strlen(szJsonObjArrOfArr) || strcmp(szSmall, szJsonObjArrOfArr) != 0)
  {
    TjLogFailed(len, szSmall, strlen(szJsonObjArrOfArr), szJsonObjArrOfArr);
    FlyTestFailed();
  }
  len = TjPutObjArrOfArr(szSmall, sizeof(szSmall), TRUE);
  if(len != strlen(szJsonObjArrOfArrPretty) || strcmp(szSmall, szJsonObjArrOfArrPretty) != 0)
  {
    TjLogFailed(len, szSmall, strlen(szJsonObjArrOfArrPretty), szJsonObjArrOfArrPretty);
    FlyTestFailed();
  }

  // compact
  len = TjPutMoreComplex(NULL, 0, FALSE);
  if(len != strlen(szJson3Complex))
  {
    TjLogFailed(len, "", strlen(szJson3Complex), szJson3Complex);
    FlyTestFailed();
  }
  szJson = FlyAlloc(len + 1);
  if(!szJson)
    FlyTestFailed();
  len2 = TjPutMoreComplex(szJson, len + 1, FALSE);
  if(len2 != len || strcmp(szJson, szJson3Complex) != 0)
  {
    TjLogFailed(len2, szJson, strlen(szJson3Complex), szJson3Complex);
    FlyTestFailed();
  }
  FlyFree(szJson);
  szJson = NULL;

  // pretty
  len = TjPutMoreComplex(NULL, 0, TRUE);
  if(len != strlen(szJson3ComplexPretty))
  {
    TjLogFailed(len, "", strlen(szJson3ComplexPretty), szJson3ComplexPretty);
    FlyTestFailed();
  }
  szJson = FlyAlloc(len + 1);
  if(!szJson)
    FlyTestFailed();
  len2 = TjPutMoreComplex(szJson, len + 1, TRUE);
  if(len2 != len || strcmp(szJson, szJson3ComplexPretty) != 0)
  {
    TjLogFailed(len2, szJson, strlen(szJson3ComplexPretty), szJson3ComplexPretty);
    FlyTestFailed();
  }
  FlyFree(szJson);

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Walk the more complex example, including array-of-arrays, with FlyJson getters.

  Walks the expected literal and also a freshly encoded buffer, so encode/decode stay in sync.

  @ingroup    ned_test
  @returns    none
*///-----------------------------------------------------------------------------------------------
void TcJsonGetMoreComplex(void)
{
  size_t      len;
  char       *szJson  = NULL;

  FlyTestBegin();

  if(!TjGetMoreComplex(szJson3Complex))
    FlyTestFailed();
  if(!TjGetMoreComplex(szJson3ComplexPretty))
    FlyTestFailed();

  // walk what we just encoded (fails on unpatched FlyJson, which omits commas)
  len = TjPutMoreComplex(NULL, 0, FALSE);
  szJson = FlyAlloc(len + 1);
  if(!szJson)
    FlyTestFailed();
  if(TjPutMoreComplex(szJson, len + 1, FALSE) != len)
    FlyTestFailed();
  if(!TjGetMoreComplex(szJson))
  {
    FlyTestPrintf("walk of encoded JSON failed:\n%s\n", szJson);
    FlyTestFailed();
  }
  FlyFree(szJson);
  szJson = NULL;

  len = TjPutMoreComplex(NULL, 0, TRUE);
  szJson = FlyAlloc(len + 1);
  if(!szJson)
    FlyTestFailed();
  if(TjPutMoreComplex(szJson, len + 1, TRUE) != len || !TjGetMoreComplex(szJson))
    FlyTestFailed();
  FlyFree(szJson);

  // top-level array of arrays
  {
    const char   *szArr;
    const char   *szRow;
    flyJsonType_t type;
    char          szSmall[256];

    if(TjPutArrOfArr(szSmall, sizeof(szSmall), FALSE) != strlen(szJsonArrOfArr))
      FlyTestFailed();
    szArr = FlyJsonGetObj(szSmall);
    if(!szArr || FlyJsonGetCount(szArr) != 2)
      FlyTestFailed();
    szRow = FlyJsonGetScalar(szArr, 0, &type);
    if(!szRow || type != FLYJSON_ARRAY || FlyJsonGetCount(szRow) != 2)
      FlyTestFailed();
    if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 0, &type)) != 1)
      FlyTestFailed();
    if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 1, &type)) != 2)
      FlyTestFailed();
    szRow = FlyJsonGetScalar(szArr, 1, &type);
    if(!szRow || type != FLYJSON_ARRAY || FlyJsonGetCount(szRow) != 1)
      FlyTestFailed();
    if(FlyJsonGetNumber(FlyJsonGetScalar(szRow, 0, &type)) != 3)
      FlyTestFailed();
  }

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Test function TcJsonIsJson()

  @ingroup    ned_test
  @returns    none
*///-----------------------------------------------------------------------------------------------
void TcJsonIsJson(void)
{
  const char szNotJson1[] = "{}";
  const char szNotJson2[] = " \"key without\" : \"array or obj\" ";
  const char szIsJson[]   = "[ \"key with\" : \"array\" ]";

  FlyTestBegin();

  if(!FlyJsonIsJson(szJson2Simple))
    FlyTestFailed();

  if(!FlyJsonIsJson(szIsJson))
    FlyTestFailed();

  if(!FlyJsonIsJson(szJson2Complex))
    FlyTestFailed();

  if(FlyJsonIsJson(szNotJson1))
    FlyTestFailed();

  if(FlyJsonIsJson(szNotJson2))
    FlyTestFailed();

  FlyTestEnd();
}

/*-------------------------------------------------------------------------------------------------
  Test each function
*///-----------------------------------------------------------------------------------------------
int main(int argc, const char *argv[])
{
  const char          szName[] = "test_json";
  const sTestCase_t   aTestCases[] =
  {
    { "TcJsonPutSimple",  TcJsonPutSimple },
    { "TcJsonPutComplex", TcJsonPutComplex },
    { "TcJsonGetSimple",  TcJsonGetSimple },
    { "TcJsonGetComplex",     TcJsonGetComplex },
    { "TcJsonPutMoreComplex", TcJsonPutMoreComplex },
    { "TcJsonGetMoreComplex", TcJsonGetMoreComplex },
    { "TcJsonIsJson",         TcJsonIsJson },
  };
  hTestSuite_t        hSuite;
  int                 ret;

  // set up signal handling and logging
  // NedSigSetExit(argv[0], NULL);
  // FlyTestMaskSet(NEDLOG_JSON);

  FlyTestInit(szName, argc, argv);
  hSuite = FlyTestNew(szName, NumElements(aTestCases), aTestCases);
  FlyTestRun(hSuite);
  ret = FlyTestSummary(hSuite);
  FlyTestFree(hSuite);

  return ret;
}
