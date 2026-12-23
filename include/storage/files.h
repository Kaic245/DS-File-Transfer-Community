#pragma once
#include <stddef.h>
#include <stdint.h>
namespace files {
constexpr size_t PathMax = 220;
constexpr size_t NameMax = 100;
enum class Device { Flashcart, DsiSd };
const char* root();
bool selectDevice(Device device);
bool validName(const char* name);
bool validPath(const char* path);
bool fullPath(char* out, size_t size, const char* path, const char* name);
bool space(uint64_t& freeBytes, uint64_t& totalBytes);
bool mkdirAt(const char* path, const char* name);
// JSON page with up to 12 entries. next is -1 at the end.
bool list(const char* path, unsigned offset, char* out, size_t capacity, int& next);
bool removePartial(const char* path, const char* name);
bool restoreBackup(const char* path, const char* name);
}

namespace files {
int directories(const char* path,unsigned offset,char names[6][101],bool& more);
}
