/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef nsDOMString_h_
#define nsDOMString_h_

#include "nsMaybeWideString.h"
#include "nsString.h"

inline bool DOMStringIsNull(const nsAString& aString) {
  return aString.IsVoid();
}

inline void SetDOMStringToNull(nsAString& aString) { aString.SetIsVoid(true); }

template <size_t N>
inline void SetDOMStringToNull(nsMaybeWideAutoStringN<N>& aString) {
  aString.SetIsVoid();
}

#endif /* nsDOMString_h_ */
