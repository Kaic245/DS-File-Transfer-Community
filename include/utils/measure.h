#pragma once
#include <stdint.h>
#include <sys/time.h>

inline uint64_t measureMicros()
{
    struct timeval t;
    gettimeofday(&t, nullptr);
    return (uint64_t)t.tv_sec * 1000000 + t.tv_usec;
}

inline uint64_t measureElapsed(uint64_t start)
{
    uint64_t now = measureMicros();
    return now >= start ? now - start : 0;
}
