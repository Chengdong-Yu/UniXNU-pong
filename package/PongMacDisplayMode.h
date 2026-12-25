#pragma once

#include <stdint.h>

namespace PongMacDisplayMode {
constexpr uint32_t Width = 1080;
constexpr uint32_t Height = 2412;
constexpr uint32_t Pitch = Width * 4;
constexpr uint32_t DefaultHz = 120;
constexpr uint32_t PanelWidthMm = 69;
constexpr uint32_t PanelHeightMm = 156;
constexpr uint32_t PanelDpi = (Height * 254 + PanelHeightMm * 5) / (PanelHeightMm * 10);
constexpr uint16_t ProductId = 1;

struct PhysicalSize {
    uint32_t width, height;
};

constexpr PhysicalSize physicalSize(bool landscape)
{
    return landscape ? PhysicalSize{PanelHeightMm, PanelWidthMm} : PhysicalSize{PanelWidthMm, PanelHeightMm};
}

struct Axis {
    uint32_t active, front, sync, back;
    constexpr uint32_t blank() const { return front + sync + back; }
    constexpr uint32_t total() const { return active + blank(); }
};

constexpr Axis PanelHorizontal = {Width, 100, 8, 92};
constexpr Axis PanelVertical = {Height, 14, 2, 22};
constexpr uint32_t EdidVerticalFront = 60;

inline void timing(uint32_t width, uint32_t height, bool landscape, Axis &horizontal, Axis &vertical)
{
    if (landscape && width == Height && height == Width) {
        horizontal = PanelVertical;
        vertical = {Width, EdidVerticalFront, PanelHorizontal.sync,
                    PanelHorizontal.blank() - EdidVerticalFront - PanelHorizontal.sync};
    } else if (width == Width && height == Height) {
        horizontal = PanelHorizontal;
        vertical = PanelVertical;
    } else {
        horizontal = {width, 48, 32, 80};
        vertical = {height, 3, 6, 14};
    }
}
}
