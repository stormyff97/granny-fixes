// Round-trip test for the Granny 2.9 Round* fix (see rounding-fix/README.md).
// BinormalInt16 -> Real32 -> BinormalInt16 must give back the original value.
// Build it 64-bit with your licensed Granny headers and library.

#include "granny.h"

#include <cstdint>
#include <cstdio>

int main()
{
    granny_data_type_definition Compressed[] = {
        {GrannyBinormalInt16Member, "N", 0, 1}, {GrannyEndMember}};
    granny_data_type_definition Float[] = {
        {GrannyReal32Member, "N", 0, 1}, {GrannyEndMember}};

    int Errors = 0;
    const int16_t Samples[] = {-5, -1, -32767, -1000, 5, 1000, 0};
    for (int16_t V : Samples)
    {
        float F = 0.0f;
        int16_t R = 0;
        GrannyConvertVertexLayouts(1, Compressed, &V, Float, &F);
        GrannyConvertVertexLayouts(1, Float, &F, Compressed, &R);
        std::printf("%6d -> %.9g -> %6d %s\n", V, F, R, V == R ? "OK" : "WRONG");
        Errors += (V != R);
    }

    // Whole range.
    int RangeErrors = 0;
    for (int V = -32767; V <= 32767; ++V)
    {
        int16_t In = (int16_t)V, Out = 0;
        float F = 0.0f;
        GrannyConvertVertexLayouts(1, Compressed, &In, Float, &F);
        GrannyConvertVertexLayouts(1, Float, &F, Compressed, &Out);
        RangeErrors += (In != Out);
    }
    std::printf("full BinormalInt16 range: %d values changed\n", RangeErrors);
    return (Errors || RangeErrors) ? 1 : 0;
}
