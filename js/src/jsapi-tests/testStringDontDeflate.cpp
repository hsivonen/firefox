/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "jsapi-tests/tests.h"

#include "mozilla/StringBuffer.h"

#include "js/GCAPI.h"
#include "js/String.h"
#include "util/Text.h"

static const char16_t latin1Chars[] = u"caf\u00E9";
static const size_t latin1Len = js_strlen(latin1Chars);

struct NoOpExternalStringCallbacks : public JSExternalStringCallbacks {
  void finalize(JS::Latin1Char* chars) const override {}
  void finalize(char16_t* chars) const override {}
  size_t sizeOfBuffer(const JS::Latin1Char* chars,
                      mozilla::MallocSizeOf mallocSizeOf) const override {
    return 0;
  }
  size_t sizeOfBuffer(const char16_t* chars,
                      mozilla::MallocSizeOf mallocSizeOf) const override {
    return 0;
  }
};

static const NoOpExternalStringCallbacks noOpCallbacks;

BEGIN_TEST(testStringDontDeflate) {
  // Don't purge the ExternalStringCache.
  js::gc::AutoSuppressGC suppress(cx);

  JS::Rooted<JSString*> str(cx);

  str = JS_NewUCStringCopyN(cx, latin1Chars, latin1Len);
  CHECK(str);
  CHECK(JS::StringHasLatin1Chars(str));

  str = JS_NewUCStringCopyNDontDeflate(cx, latin1Chars, latin1Len);
  CHECK(str);
  CHECK(!JS::StringHasLatin1Chars(str));
  CHECK(StringEquals(str, latin1Chars));

  // The deflating calls populate the ExternalStringCache with Latin1 strings,
  // which the non-deflating calls must not return.
  bool allocatedExternal;
  str = JS_NewMaybeExternalUCString(cx, latin1Chars, latin1Len, &noOpCallbacks,
                                    &allocatedExternal);
  CHECK(str);
  CHECK(JS::StringHasLatin1Chars(str));
  CHECK(!allocatedExternal);

  str = JS_NewMaybeExternalUCStringDontDeflate(
      cx, latin1Chars, latin1Len, &noOpCallbacks, &allocatedExternal);
  CHECK(str);
  CHECK(!JS::StringHasLatin1Chars(str));
  CHECK(allocatedExternal);
  CHECK(StringEquals(str, latin1Chars));

  RefPtr<mozilla::StringBuffer> buffer =
      mozilla::StringBuffer::Create(latin1Chars, latin1Len);
  CHECK(buffer);

  str = JS::NewStringFromKnownLiveTwoByteBuffer(cx, buffer, latin1Len);
  CHECK(str);
  CHECK(JS::StringHasLatin1Chars(str));

  str =
      JS::NewStringFromKnownLiveTwoByteBufferDontDeflate(cx, buffer, latin1Len);
  CHECK(str);
  CHECK(!JS::StringHasLatin1Chars(str));
  CHECK(StringEquals(str, latin1Chars));

  return true;
}

bool StringEquals(JSString* str, const char16_t* expected) {
  JSString* expectedStr = JS_NewUCStringCopyZ(cx, expected);
  int32_t result;
  return expectedStr && JS_CompareStrings(cx, str, expectedStr, &result) &&
         result == 0;
}
END_TEST(testStringDontDeflate)
