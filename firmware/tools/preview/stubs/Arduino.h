// Minimal Arduino stand-in so the drawing code can be compiled on a computer.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <algorithm>

#define PROGMEM
#define pgm_read_byte(a) (*(const uint8_t *)(a))
#define pgm_read_word(a) (*(const uint16_t *)(a))
#define pgm_read_dword(a) (*(const uint32_t *)(a))
typedef bool boolean;
class __FlashStringHelper;
class String { public: const char *c_str() const { return ""; } unsigned length() const { return 0; } };
#define radians(d) ((d) * M_PI / 180.0)
using std::max;
using std::min;
#include "Print.h"
