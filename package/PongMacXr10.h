#pragma once
#include <stdint.h>

namespace PongMacXr10 {
constexpr uint32_t sdrCode(uint16_t word)
{
    constexpr uint32_t Black = 384, White = 895;
    const uint32_t code = word >> 6;
    if (code <= Black) return 0;
    if (code >= White) return 255;
    return ((code - Black) * 255 + (White - Black) / 2) / (White - Black);
}

constexpr uint32_t pixel(uint64_t packed)
{
    return 0xff000000U | sdrCode(uint16_t(packed)) |
        (sdrCode(uint16_t(packed >> 16)) << 8) |
        (sdrCode(uint16_t(packed >> 32)) << 16);
}
}
