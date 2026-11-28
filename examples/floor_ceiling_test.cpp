// GrannyScaleImage box-filter test for the Floor/Ceiling fix
// (see floor-ceiling-fix/README.md). Build it 64-bit with your licensed
// Granny headers and library.

#include "granny.h"

#include <cstdint>
#include <cstdio>

int main()
{
    const uint8_t S[5] = {10, 200, 60, 250, 30};
    uint8_t Src[5 * 4], Dst[5 * 4];
    for (int i = 0; i < 5; ++i)
        for (int c = 0; c < 4; ++c)
            Src[i * 4 + c] = S[i];

    // Box, magnification 3 -> 5: expected 10 10 200 200 60
    GrannyScaleImage(GrannyBoxPixelFilter, 3, 1, 3 * 4, Src, 5, 1, 5 * 4, Dst);
    const bool UpOk = Dst[0] == 10 && Dst[4] == 10 && Dst[8] == 200 && Dst[12] == 200 && Dst[16] == 60;
    std::printf("3->5: %d %d %d %d %d %s\n", Dst[0], Dst[4], Dst[8], Dst[12], Dst[16], UpOk ? "OK" : "WRONG");

    // Box, minification 5 -> 3: expected 105 130 140
    GrannyScaleImage(GrannyBoxPixelFilter, 5, 1, 5 * 4, Src, 3, 1, 3 * 4, Dst);
    const bool DownOk = Dst[0] == 105 && Dst[4] == 130 && Dst[8] == 140;
    std::printf("5->3: %d %d %d %s\n", Dst[0], Dst[4], Dst[8], DownOk ? "OK" : "WRONG");

    return (UpOk && DownOk) ? 0 : 1;
}
