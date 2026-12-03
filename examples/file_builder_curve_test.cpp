// Granny 2.9 builder fixes test (granny-fixes repository):
//   1. EndTrackGroup:             InitialPlacement / LoopTranslation not initialized
//      (endtrackgroup-uninitialized-fix)
//   2. BeginFileInMemory:         StringDatabaseCRC not initialized
//      (beginfileinmemory-uninitialized-fix)
//   3. CurveMakeStaticDaK32fC32f: Padding not initialized
//   4. DaK32fC32f identity curve: integer division by zero in the track group builder
//      (dak32fc32f-identity-padding-fix, both)
//
// Build it 64-bit with your licensed Granny headers and library, for example
//   g++ -O1 -I<granny.h dir> file_builder_curve_test.cpp <granny lib> -o test
//   cl /O1 /EHsc /I<granny.h dir> file_builder_curve_test.cpp granny2_x64.lib
// Exit code 0 means no defect found. The test installs an allocator that fills
// new memory with 0xAA, so uninitialized bytes show up deterministically. Test 4
// runs in a child process on POSIX (the defect kills the process with SIGFPE);
// on Windows it uses SEH.

#include "granny.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#include <malloc.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

// ---------------------------------------------------------------------------
// 0xAA-filling allocator

static void *FillAllocate(char const *, granny_int32x, granny_uintaddrx Alignment,
                          granny_uintaddrx Size, granny_int32x)
{
    if (Alignment < sizeof(void *)) Alignment = sizeof(void *);
#if defined(_WIN32)
    void *Memory = _aligned_malloc(Size ? Size : 1, Alignment);
#else
    void *Memory = 0;
    if (posix_memalign(&Memory, Alignment, Size ? Size : 1) != 0) Memory = 0;
#endif
    if (Memory) memset(Memory, 0xAA, Size);
    return Memory;
}

static void FillDeallocate(char const *, granny_int32x, void *Memory)
{
#if defined(_WIN32)
    _aligned_free(Memory);
#else
    free(Memory);
#endif
}

static bool AllZero(void const *Data, size_t Size)
{
    unsigned char const *Bytes = (unsigned char const *)Data;
    for (size_t i = 0; i < Size; ++i)
        if (Bytes[i] != 0) return false;
    return true;
}

// ---------------------------------------------------------------------------
// 1. EndTrackGroup

static bool TestEndTrackGroup()
{
    granny_track_group_builder *Builder = GrannyBeginTrackGroup("test", 0, 0, 0, false);
    granny_track_group *Group = GrannyEndTrackGroup(Builder);
    if (!Group) { std::printf("1 EndTrackGroup: no track group\n"); return false; }

    bool const PlacementOk = AllZero(&Group->InitialPlacement, sizeof(Group->InitialPlacement));
    bool const LoopOk = AllZero(Group->LoopTranslation, sizeof(Group->LoopTranslation));
    std::printf("1 EndTrackGroup: InitialPlacement %s, LoopTranslation %s\n",
                PlacementOk ? "zeroed" : "NOT initialized", LoopOk ? "zeroed" : "NOT initialized");
    GrannyFreeBuilderResult(Group);
    return PlacementOk && LoopOk;
}

// ---------------------------------------------------------------------------
// 2. BeginFileInMemory

static bool TestBeginFileInMemory()
{
    granny_file_builder *Builder =
        GrannyBeginFileInMemory(1, 0x80000000u, GrannyGRNFileMV_ThisPlatform, 4096);
    if (!Builder) { std::printf("2 BeginFileInMemory: no builder\n"); return false; }

    // A minimal root object, so the file can be read back.
    static granny_data_type_definition RootType[] = {
        {GrannyInt32Member, "Value"},
        {GrannyEndMember}};
    granny_int32 Root = 42;
    granny_file_data_tree_writer *TreeWriter = GrannyBeginFileDataTreeWriting(RootType, &Root, 0, 0);
    GrannyWriteDataTreeToFileBuilder(TreeWriter, Builder);
    GrannyEndFileDataTreeWriting(TreeWriter);

    granny_file_writer *Writer = GrannyCreateMemoryFileWriter(4096);
    bool const Written = GrannyEndFileToWriter(Builder, Writer);
    granny_uint8 *Buffer = 0;
    granny_int32x BufferSize = 0;
    GrannyStealMemoryWriterBuffer(Writer, &Buffer, &BufferSize);
    GrannyCloseFileWriter(Writer);
    if (!Written || !Buffer) { std::printf("2 BeginFileInMemory: write failed\n"); return false; }

    granny_file *File = GrannyReadEntireFileFromMemory(BufferSize, Buffer);
    if (!File) { std::printf("2 BeginFileInMemory: read failed\n"); GrannyFreeMemoryWriterBuffer(Buffer); return false; }

    granny_uint32 const Crc = File->Header->StringDatabaseCRC;
    std::printf("2 BeginFileInMemory: StringDatabaseCRC 0x%08x (%s)\n", (unsigned)Crc,
                Crc == 0 ? "zero" : "NOT initialized");
    GrannyFreeFile(File);
    GrannyFreeMemoryWriterBuffer(Buffer);
    return Crc == 0;
}

// ---------------------------------------------------------------------------
// 3. CurveMakeStaticDaK32fC32f

static bool TestDaK32fC32fPadding()
{
    granny_curve2 Curve;
    granny_curve_data_da_k32f_c32f *Data =
        (granny_curve_data_da_k32f_c32f *)FillAllocate(0, 0, 16, sizeof(granny_curve_data_da_k32f_c32f), 0);
    granny_real32 const Knots[2] = {0.0f, 1.0f};
    granny_real32 const Controls[6] = {0, 0, 0, 1, 1, 1};
    GrannyCurveMakeStaticDaK32fC32f(&Curve, Data, 2, 1, 3, Knots, Controls);

    unsigned const Padding = (unsigned)(granny_uint16)Data->Padding;
    std::printf("3 CurveMakeStaticDaK32fC32f: Padding 0x%04x (%s)\n", Padding,
                Padding == 0 ? "zero" : "NOT initialized");
    FillDeallocate(0, 0, Data);
    return Padding == 0;
}

// ---------------------------------------------------------------------------
// 4. DaK32fC32f identity curve in the track group builder

static granny_real32 const IdentityVector[16] = {0};

static int RunIdentityPush()
{
    // The identity curve as CompressCurve returns it when the caller asks for
    // DaK32fC32f as IdentityCompressionType (samples equal to the identity).
    granny_bspline_solver *Solver = GrannyAllocateBSplineSolver(3, 8, 4);
    granny_data_type_definition *Types[1] = {GrannyCurveDataDaK32fC32fType};
    granny_compress_curve_parameters Params;
    memset(&Params, 0, sizeof(Params));
    Params.DesiredDegree = 2;
    Params.AllowDegreeReduction = true;
    Params.ErrorTolerance = 0.01f;
    Params.C0Threshold = 0.0f;
    Params.C1Threshold = 0.0f;
    Params.PossibleCompressionTypes = Types;
    Params.PossibleCompressionTypesCount = 1;
    Params.ConstantCompressionType = GrannyCurveDataDaK32fC32fType;
    Params.IdentityCompressionType = GrannyCurveDataDaK32fC32fType;
    Params.IdentityVector = IdentityVector;

    granny_real32 Samples[8 * 3] = {0};
    bool Achieved = false;
    granny_curve2 *Identity = GrannyCompressCurve(Solver, 0, &Params, Samples, 3, 8, 1.0f / 30.0f, &Achieved);
    if (!Identity || !GrannyCurveIsIdentity(Identity)) return 2;

    granny_track_group_builder *Builder = GrannyBeginTrackGroup("test", 0, 1, 0, false);
    GrannyBeginTransformTrack(Builder, "bone", 0);
    GrannySetTransformTrackPositionCurve(Builder, Identity);   // divided by zero here before the fix
    GrannySetTransformTrackOrientationCurve(Builder, Identity);
    GrannySetTransformTrackScaleShearCurve(Builder, Identity);
    GrannyEndTransformTrack(Builder);
    granny_track_group *Group = GrannyEndTrackGroup(Builder);
    bool const Ok = Group && Group->TransformTrackCount == 1 &&
                    GrannyCurveIsIdentity(&Group->TransformTracks[0].PositionCurve);
    GrannyFreeBuilderResult(Group);
    GrannyFreeBuilderResult(Identity);
    GrannyDeallocateBSplineSolver(Solver);
    return Ok ? 0 : 3;
}

static bool TestIdentityPush()
{
#if defined(_WIN32)
    int Result = 0;
    __try { Result = RunIdentityPush(); }
    __except (GetExceptionCode() == EXCEPTION_INT_DIVIDE_BY_ZERO ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    { Result = -1; }
#else
    std::fflush(stdout);
    pid_t Child = fork();
    if (Child == 0) _exit(RunIdentityPush());
    int Status = 0;
    waitpid(Child, &Status, 0);
    int const Result = WIFEXITED(Status) ? WEXITSTATUS(Status) : -1;
#endif
    std::printf("4 DaK32fC32f identity in the track group builder: %s\n",
                Result == 0 ? "accepted as identity" :
                Result == -1 ? "CRASHED (integer division by zero)" : "unexpected result");
    return Result == 0;
}

// ---------------------------------------------------------------------------

int main()
{
    GrannySetAllocator(FillAllocate, FillDeallocate);

    bool Ok = true;
    Ok &= TestEndTrackGroup();
    Ok &= TestBeginFileInMemory();
    Ok &= TestDaK32fC32fPadding();
    Ok &= TestIdentityPush();

    std::printf("RESULT: %s\n", Ok ? "no defect" : "defect present");
    return Ok ? 0 : 1;
}
