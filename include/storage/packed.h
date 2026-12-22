#pragma once
#include <stdint.h>
#include <stddef.h>

namespace packed {
void begin(uint32_t expected);
bool feed(const char* data, size_t size);
bool complete();
uint32_t outputBytes();
uint32_t blocks();
uint64_t decodeMicros();
}
