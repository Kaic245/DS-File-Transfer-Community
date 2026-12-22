#include "storage/packed.h"
#include "storage/upload.h"
#include "utils/measure.h"
#include <string.h>

namespace packed {
static unsigned char block[32768], output[32768], head[12];
static size_t headUsed, used, stored;
static uint32_t rawSize, checksum, expectedBytes, written, count;
static uint64_t decodeTime;
static bool raw;

static uint32_t le32(const unsigned char* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t crcTable[256];
static bool tableReady;

static void initCrc()
{
    if (tableReady) return;
    for (unsigned i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int j = 0; j < 8; ++j) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1)));
        crcTable[i] = c;
    }
    tableReady = true;
}

static uint32_t crc32(const unsigned char* p, size_t n)
{
    uint32_t c = ~0u;
    while (n--) c = crcTable[(c ^ *p++) & 255] ^ (c >> 8);
    return ~c;
}
static bool expand()
{
    size_t i = 0, o = 0;
    while (i < stored) {
        unsigned token = block[i++];
        size_t literals = token >> 4;
        if (literals == 15) {
            unsigned x;
            do { if (i >= stored) return false; x = block[i++]; literals += x; } while (x == 255);
        }
        if (literals > stored-i || literals > rawSize-o) return false;
        memcpy(output+o, block+i, literals); i += literals; o += literals;
        if (i == stored) return o == rawSize;
        if (stored-i < 2) return false;
        unsigned offset = block[i] | ((unsigned)block[i+1] << 8); i += 2;
        if (!offset || offset > o) return false;
        size_t match = (token & 15) + 4;
        if ((token & 15) == 15) {
            unsigned x;
            do { if (i >= stored) return false; x = block[i++]; match += x; } while (x == 255);
        }
        if (match > rawSize-o) return false;
        // Matches may overlap.
        while (match) {
            size_t n = match < offset ? match : offset;
            memcpy(output+o, output+o-offset, n);
            o += n; match -= n;
        }
    }
    return o == rawSize;
}

void begin(uint32_t expected)
{
    initCrc();
    headUsed = used = stored = 0;
    expectedBytes = expected;
    written = count = 0;
    decodeTime = 0;
}

bool feed(const char* data, size_t size)
{
    const unsigned char* p = (const unsigned char*)data;
    while (size) {
        if (headUsed < sizeof(head)) {
            size_t n = sizeof(head)-headUsed;
            if (n > size) n = size;
            memcpy(head+headUsed,p,n); headUsed += n; p += n; size -= n;
            if (headUsed < sizeof(head)) continue;
            rawSize = le32(head);
            uint32_t field = le32(head+4);
            raw = (field & 0x80000000u) != 0;
            stored = field & 0x7fffffffu;
            checksum = le32(head+8);
            if (!rawSize || rawSize > sizeof(output) || !stored || stored > sizeof(block) ||
                (raw && stored != rawSize) || rawSize > expectedBytes-written) return false;
            used = 0;
        }
        size_t n = stored-used;
        if (n > size) n = size;
        memcpy(block+used,p,n); used += n; p += n; size -= n;
        if (used == stored) {
            uint64_t t = measureMicros();
            bool ok = raw ? (memcpy(output,block,rawSize), true) : expand();
            if (ok) ok = crc32(output,rawSize) == checksum;
            decodeTime += measureElapsed(t);
            if (!ok || !storage::writeUpload(output,rawSize)) return false;
            written += rawSize; ++count; headUsed = used = 0;
        }
    }
    return true;
}

bool complete() { return headUsed == 0 && written == expectedBytes; }
uint32_t outputBytes() { return written; }
uint32_t blocks() { return count; }
uint64_t decodeMicros() { return decodeTime; }
}
