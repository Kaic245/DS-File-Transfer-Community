#include "ui/qr_screen.h"
#include "utils/qrcodegen.h"
#include <nds.h>

namespace ui {
static u16* pixels = nullptr;
static const u16 white = RGB15(31,31,31) | BIT(15);
static const u16 black = BIT(15);

void clearQr()
{
    if (pixels) for (int i = 0; i < 256 * 256; ++i) pixels[i] = white;
}

void initQr()
{
    videoSetMode(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    int bg = bgInit(2, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    pixels = bgGetGfxPtr(bg);
    clearQr();
}

bool showQr(const char* url)
{
    static uint8_t temp[qrcodegen_BUFFER_LEN_FOR_VERSION(4)];
    static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(4)];
    clearQr();
    if (!pixels || !qrcodegen_encodeText(url, temp, code, qrcodegen_Ecc_LOW,
            1, 4, qrcodegen_Mask_AUTO, true)) return false;
    int size = qrcodegen_getSize(code);
    int scale = 192 / (size + 8);
    int left = (256 - size * scale) / 2;
    int top = (192 - size * scale) / 2;
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            if (qrcodegen_getModule(code, x, y))
                for (int dy = 0; dy < scale; ++dy)
                    for (int dx = 0; dx < scale; ++dx)
                        pixels[(top + y * scale + dy) * 256 + left + x * scale + dx] = black;
    return true;
}
}
