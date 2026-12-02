/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef nsMaybeWideString_h
#define nsMaybeWideString_h

#include <new>
#include <type_traits>
#include <utility>

#include "mozilla/Attributes.h"
#include "mozilla/Latin1.h"
#include "nsReadableUtils.h"
#include "nsString.h"

namespace mozilla::detail {

// Helper type for working with a nsTString type which may or may not be holding
// UTF-16 data. Uses an internal class flag to distinguish between variants
// with an internal union. As with the rest of XPCOM strings, there is no type
// system enforcement of Latin1 vs. UTF-8 semantics for the byte-code-unit case.
// However, the motivating use case UTF-16 or Latin1 in WebIDL bindings.
//
// When used in binding code as a return value, it is assumed that when DOM code
// puts a string in the wide/UTF-16 mode, it knows that is has a string that
// has to be in the wide/UTF-16 mode and can't be represented as Latin1.
// Therefore, the binding code that converts the string to a JSString does not
// check if the string could be deflated to Latin1.
//
// When DOM code does not know that a wide/UTF-16-mode string has to be in the
// wide/UTF-16 mode, it is the DOM code's responsibility to use
// CopyUTF16toLatin1OrUTF16 to try to deflate the string. For short strings,
// this is less efficient than what happens with the default DOMString binding
// code that deflates directly into JSString storage.
template <typename Wide, typename Byte>
class nsTMaybeWideString {
 public:
  using size_type = size_t;

  using ClassFlags = StringClassFlags;
  using DataFlags = StringDataFlags;

  using WideType = Wide;
  using ByteType = Byte;

  static_assert(
      std::is_base_of_v<mozilla::detail::nsTStringRepr<char16_t>, Wide>);
  static_assert(std::is_base_of_v<mozilla::detail::nsTStringRepr<char>, Byte>);

  struct WideTag {};
  struct ByteTag {};

  enum class Mode : bool { ByteMode, WideMode };

  nsTMaybeWideString() : mByte() {}

  // Creates an empty string of the kind chosen at run time.
  explicit nsTMaybeWideString(Mode aMode) {
    if (aMode == Mode::WideMode) {
      new (&mWide) WideType();
    } else {
      new (&mByte) ByteType();
    }
  }

  template <typename... Args>
  explicit nsTMaybeWideString(const WideTag&, Args&&... aArgs)
      : mWide(std::forward<Args>(aArgs)...) {}
  template <typename... Args>
  explicit nsTMaybeWideString(const ByteTag&, Args&&... aArgs)
      : mByte(std::forward<Args>(aArgs)...) {}

  // NOTE: These can be implemented, but it'll be somewhat tedious to write out
  // the conditions and cases.
  nsTMaybeWideString(const nsTMaybeWideString& aOther) = delete;
  nsTMaybeWideString& operator=(const nsTMaybeWideString&) = delete;

  // Does this nsMaybeWideString hold a wide or narrow string?
  bool IsWide() const {
    return !!(mCommonPrefix.mClassFlags & ClassFlags::WIDE_CHARS);
  }
  bool IsByte() const { return !IsWide(); }

  size_type Length() const { return mCommonPrefix.mLength; }
  bool IsEmpty() const { return Length() == 0; }

  DataFlags GetDataFlags() const { return mCommonPrefix.mDataFlags; }

  bool IsLiteral() const { return !!(GetDataFlags() & DataFlags::LITERAL); }

  bool IsVoid() const { return !!(GetDataFlags() & DataFlags::VOIDED); }

  bool IsTerminated() const {
    return !!(GetDataFlags() & DataFlags::TERMINATED);
  }

  // Read the value as a wide string.
  const WideType& AsWide() const {
    MOZ_ASSERT(IsWide());
    return mWide;
  }
  WideType& AsWide() {
    MOZ_ASSERT(IsWide());
    return mWide;
  }

  const ByteType& AsByte() const {
    MOZ_ASSERT(IsByte());
    return mByte;
  }
  ByteType& AsByte() {
    MOZ_ASSERT(IsByte());
    return mByte;
  }

  template <typename U>
  void AssignWide(U&& aWide) {
    if (IsByte()) {
      mByte.~ByteType();
      new (&mWide) WideType(std::forward<U>(aWide));
    } else {
      mWide = std::forward<U>(aWide);
    }
  }

  template <typename U>
  void AssignByte(U&& aByte) {
    if (IsWide()) {
      mWide.~WideType();
      new (&mByte) ByteType(std::forward<U>(aByte));
    } else {
      mByte = std::forward<U>(aByte);
    }
  }

  // Makes this an empty wide string regardless of the previous state. This is
  // cheap when called on an empty byte string, such as a default-constructed
  // nsTMaybeWideString.
  void ResetToWide() {
    if (IsByte()) {
      mByte.~ByteType();
      new (&mWide) WideType();
    } else {
      mWide.Truncate();
    }
  }

  // Makes this an empty byte string regardless of the previous state.
  void ResetToByte() {
    if (IsWide()) {
      mWide.~WideType();
      new (&mByte) ByteType();
    } else {
      mByte.Truncate();
    }
  }

  void SetIsVoid() {
    if (IsWide()) {
      mWide.~WideType();
      new (&mByte) ByteType();
    }
    AsByte().SetIsVoid(true);
  }

  // Views this string as the abstract nsAMaybeWideString, analogously to
  // viewing an nsAutoString as an nsAString.
  operator const nsTMaybeWideString<nsAString, nsACString>&() const
    requires(!std::is_same_v<Wide, nsAString> ||
             !std::is_same_v<Byte, nsACString>)
  {
    return *reinterpret_cast<const nsTMaybeWideString<nsAString, nsACString>*>(
        this);
  }

  // Views an existing byte string as an nsAMaybeWideString without copying.
  // Unlike the conversion from a wide string, which is an implicit conversion
  // declared in nsTStringRepr, this is explicit, because nsAMaybeWideString
  // doesn't say whether it is UTF-8 or Latin1.
  static const nsTMaybeWideString& FromByte(
      const nsACString& aByte MOZ_LIFETIME_BOUND)
    requires(std::is_same_v<Wide, nsAString> &&
             std::is_same_v<Byte, nsACString>)
  {
    return *reinterpret_cast<const nsTMaybeWideString*>(&aByte);
  }

  // An efficient comparison with known ASCII which can be used in common code.
  bool EqualsASCII(const char* aData, size_type aLen) const {
    return IsWide() ? AsWide().EqualsASCII(aData, aLen)
                    : AsByte().EqualsASCII(aData, aLen);
  }
  bool EqualsASCII(const char* aData) const {
    return IsWide() ? AsWide().EqualsASCII(aData) : AsByte().EqualsASCII(aData);
  }

  ~nsTMaybeWideString() {
    if (IsByte()) {
      mByte.~ByteType();
    } else {
      mWide.~WideType();
    }
  }

 private:
  // This type is exclusively used for when the common prefix of either type
  // needs to be accessed, and is never the active variant of the union.
  // Reading this while mWide or mByte is the active member relies on
  // -fno-strict-aliasing and on the layout asserted below.
  //
  // FIXME: Currently there is no common base type between wide and narrow
  // strings, and introducing one is difficult due to large amounts of legacy
  // code directly naming `mData` and `mLength`.
  struct CommonPrefix {
    void* mData;
    uint32_t mLength;
    DataFlags mDataFlags;
    // Unlike in nsTStringRepr, not const: the value read through this type
    // changes when the union switches between mWide and mByte, and
    // -fno-strict-aliasing doesn't stop the compiler from assuming that a
    // const member keeps its value.
    ClassFlags mClassFlags;

    static constexpr nsTStringReprOffsets Offsets() {
      return {
          .mDataOffset = offsetof(CommonPrefix, mData),
          .mLengthOffset = offsetof(CommonPrefix, mLength),
          .mDataFlagsOffset = offsetof(CommonPrefix, mDataFlags),
          .mClassFlagsOffset = offsetof(CommonPrefix, mClassFlags),
      };
    }
  };
  static_assert(CommonPrefix::Offsets() == nsTStringRepr<char>::Offsets());
  static_assert(CommonPrefix::Offsets() == nsTStringRepr<char16_t>::Offsets());

  union {
    CommonPrefix mCommonPrefix;
    Wide mWide;
    Byte mByte;
  };
};

}  // namespace mozilla::detail

// nsAMaybeWideString, which is declared in nsStringFwd.h, is the abstract type
// for passing a reference to any nsTMaybeWideString as an argument. A wide
// string converts to it implicitly and a byte string via FromByte(). It is
// never instantiated.
static_assert(
    std::is_same_v<nsAMaybeWideString,
                   mozilla::detail::nsTMaybeWideString<nsAString, nsACString>>);

using nsMaybeWideString =
    mozilla::detail::nsTMaybeWideString<nsString, nsCString>;

template <size_t N>
using nsMaybeWideAutoStringN =
    mozilla::detail::nsTMaybeWideString<nsAutoStringN<N>,
                                        nsAutoCStringN<N * 2>>;

using nsMaybeWideAutoString =
    nsMaybeWideAutoStringN<AutoStringDefaultStorageSize>;

// If aSource is in the wide (UTF-16) mode, assigns aSource to aDest
// using Assign. If aSource is in the byte mode, makes an expanding
// Latin1 to UTF-16 copy from aSource to aDest. Voidness is not
// preserved in the byte mode.
inline void CopyLatin1OrUTF16toUTF16(const nsAMaybeWideString& aSource,
                                     nsAString& aDest) {
  if (aSource.IsWide()) {
    aDest.Assign(aSource.AsWide());
  } else {
    // Despite its name, CopyASCIItoUTF16 converts from Latin1.
    CopyASCIItoUTF16(aSource.AsByte(), aDest);
  }
}

// Converts aSource to UTF-8, treating aSource as Latin1 if it is in the byte
// mode.
[[nodiscard]] inline bool CopyLatin1OrUTF16toUTF8(
    const nsAMaybeWideString& aSource, nsACString& aDest,
    const mozilla::fallible_t&) {
  if (aSource.IsWide()) {
    return CopyUTF16toUTF8(aSource.AsWide(), aDest, mozilla::fallible);
  }
  return CopyLatin1toUTF8(aSource.AsByte(), aDest, mozilla::fallible);
}

inline void CopyLatin1OrUTF16toUTF8(const nsAMaybeWideString& aSource,
                                    nsACString& aDest) {
  if (MOZ_UNLIKELY(
          !CopyLatin1OrUTF16toUTF8(aSource, aDest, mozilla::fallible))) {
    aDest.AllocFailed(aSource.Length());
  }
}

// If aSource contains only code points U+00FF or below, makes a
// deflating copy into Latin1. Otherwise uses AssignWide to assign
// aSource to aDest.
template <size_t N>
inline void CopyUTF16toLatin1OrUTF16(const nsAString& aSource,
                                     nsMaybeWideAutoStringN<N>& aDest) {
  if (mozilla::IsUtf16Latin1(aSource)) {
    aDest.ResetToByte();
    // Despite its name, LossyCopyUTF16toASCII converts to Latin1.
    LossyCopyUTF16toASCII(aSource, aDest.AsByte());
  } else {
    aDest.AssignWide(aSource);
  }
}

#endif  // nsMaybeWideString_h
