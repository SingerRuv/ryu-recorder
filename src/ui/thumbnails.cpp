#include "thumbnails.h"

#include <cstdint>
#include <string>
#include <utility>

#include "../capture/screen_capture.h"

namespace {

// Reduce un frame BGRA por promedio de bloque.
void Downscale(const std::vector<uint8_t>& src, int sw, int sh, std::vector<uint8_t>& dst,
               int& dw, int& dh, int maxWidth) {
    dw = maxWidth < sw ? maxWidth : sw;
    dh = sh * dw / (sw > 0 ? sw : 1);
    if (dh < 1) dh = 1;
    dst.assign(static_cast<size_t>(dw) * dh * 4, 0);

    const int bx = sw / dw > 0 ? sw / dw : 1;
    const int by = sh / dh > 0 ? sh / dh : 1;

    for (int y = 0; y < dh; ++y) {
        const int y0 = y * sh / dh;
        for (int x = 0; x < dw; ++x) {
            const int x0 = x * sw / dw;
            unsigned sum[3] = { 0, 0, 0 };
            unsigned count = 0;
            for (int yy = y0; yy < y0 + by && yy < sh; ++yy) {
                const uint8_t* row = &src[(static_cast<size_t>(yy) * sw + x0) * 4];
                for (int xx = 0; xx < bx && x0 + xx < sw; ++xx) {
                    sum[0] += row[xx * 4 + 0];
                    sum[1] += row[xx * 4 + 1];
                    sum[2] += row[xx * 4 + 2];
                    ++count;
                }
            }
            uint8_t* out = &dst[(static_cast<size_t>(y) * dw + x) * 4];
            if (count == 0) count = 1;
            out[0] = static_cast<uint8_t>(sum[0] / count);
            out[1] = static_cast<uint8_t>(sum[1] / count);
            out[2] = static_cast<uint8_t>(sum[2] / count);
            out[3] = 255;
        }
    }
}

}  // namespace

std::vector<SettingsPanel::Card> BuildThumbnails(const std::vector<DisplayInfo>& displays,
                                                 int selectedMonitor, bool capture) {
    std::vector<SettingsPanel::Card> cards;
    for (const auto& display : displays) {
        SettingsPanel::Card card;
        card.index = display.dxgiIndex;
        card.title = display.title();
        card.subtitle = display.subtitle();
        card.primary = display.primary;
        card.selected = display.dxgiIndex == selectedMonitor;

        if (capture) {
            ScreenCapture screen;
            std::wstring error;
            std::vector<uint8_t> frame;
            if (screen.Init(display.dxgiIndex, error) && screen.Snapshot(frame)) {
                std::vector<uint8_t> thumb;
                int width = 0;
                int height = 0;
                Downscale(frame, screen.Width(), screen.Height(), thumb, width, height, 360);
                card.thumbBgra = std::move(thumb);
                card.thumbWidth = width;
                card.thumbHeight = height;
            }
        }
        cards.push_back(std::move(card));
    }
    return cards;
}
