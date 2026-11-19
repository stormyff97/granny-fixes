// Example: read any .gr2 (Granny 2.9 or a 2.11/2.12 exporter with BitKnit2)
// through Granny 2.9. Build with your licensed Granny headers and library,
// plus bitknit2/granny_bitknit2.cpp.

#include "granny.h"
#include "granny_bitknit2.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static granny_file* ReadGr2FromMemory(const void* data, size_t size)
{
    std::vector<uint8_t> expanded;
    GrannyBitknit2Expansion info;
    std::string error;
    if (!granny_bitknit2_expand_file(static_cast<const uint8_t*>(data), size, expanded, info, error))
    {
        std::fprintf(stderr, "BitKnit2: %s\n", error.c_str());
        return nullptr;
    }
    // GrannyReadEntireFileFromMemory copies everything during the call:
    // the expanded buffer can go away afterwards.
    if (info.expanded)
        return GrannyReadEntireFileFromMemory((granny_int32x)expanded.size(), expanded.data());
    return GrannyReadEntireFileFromMemory((granny_int32x)size, data);
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: %s file.gr2\n", argv[0]);
        return 1;
    }
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    granny_file* file = ReadGr2FromMemory(bytes.data(), bytes.size());
    if (!file)
    {
        std::fprintf(stderr, "Granny could not read %s\n", argv[1]);
        return 1;
    }
    granny_file_info* info = GrannyGetFileInfo(file);
    std::printf("%s: %d models, %d meshes, %d animations\n", argv[1],
                info ? (int)info->ModelCount : 0,
                info ? (int)info->MeshCount : 0,
                info ? (int)info->AnimationCount : 0);
    GrannyFreeFile(file);
    return 0;
}
