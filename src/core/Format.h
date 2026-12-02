// Formatowanie liczb z przecinkiem dziesiętnym (polski zapis).

#pragma once

#include <cstdio>
#include <string>

// Liczba z przecinkiem dziesiętnym (polski zapis w UI i CLI).
inline std::string formatDecimal(double value, int decimals) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.*f", decimals, value);
  std::string s = buf;
  for (char& c : s) {
    if (c == '.') c = ',';
  }
  return s;
}
