#pragma once
#include <stdint.h>

namespace http {
struct Diagnostics {
    unsigned connections;
    unsigned requests;
    unsigned responses;
    unsigned errors;
    int errorNumber;
    const char* errorStage;
    bool uploading;
    bool verifying;
    char fileName[101];
    char recent[8][101];
    unsigned recentCount;
    uint32_t uploadBytes;
    uint32_t uploadTotal;
    uint32_t uploadFrames;
    const char* uploadResult;
    unsigned revision;
};
bool start();
void poll();
void setWifiInfo(unsigned drops, unsigned signal);
void stop();
const Diagnostics& diagnostics();
}

namespace http {
bool setDefaultPath(const char* path);
}
