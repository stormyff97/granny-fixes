// Granny 2.9 CompressCurve tolerance test (granny-fixes repository,
// compresscurve-tolerance-fix).
//
// Compresses 4000 smooth random curves (sums of two sines, 10 to 120 samples,
// dT = 1/30) allowing only DaK8uC8u, with the exporter's solver flags
// (ExtraDOFKnotZero | ForceEndpointAlignment): dimension 3 at tolerance 0.01 and
// dimension 9 at tolerance 0.001. Every curve returned with
// CurveAcheivedTolerance = true is evaluated with GrannyEvaluateCurveAtT at the
// sample times k * dT, as the runtime samples it, and compared with the samples
// (euclidean distance, the solver's own metric for these curves).
// DaK32fC32f curves are measured the same way as a check of the measurement.
//
// Build it 64-bit with your licensed Granny headers and library, for example
//   g++ -O1 -I<granny.h dir> compresscurve_tolerance_test.cpp <granny lib> -o test
//   cl /O1 /EHsc /I<granny.h dir> compresscurve_tolerance_test.cpp granny2_x64.lib
// Exit code 0 means no defect found.

#include "granny.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static granny_real32 const IdentityVector[16] = {0};

// ---------------------------------------------------------------------------
// CompressCurve tolerance

static unsigned long long Rng = 0x9E3779B97F4A7C15ull;
static float Random01()
{
    Rng = Rng * 6364136223846793005ull + 1442695040888963407ull;
    return (float)((Rng >> 40) & 0xFFFFFF) / 16777216.0f;
}

static bool TestCompressCurve()
{
    int const CurveCount = 4000;
    float const dT = 1.0f / 30.0f;
    granny_bspline_solver *Solver = GrannyAllocateBSplineSolver(3, 128, 16);
    granny_data_type_definition *Types[1] = {GrannyCurveDataDaK8uC8uType};

    int Declared = 0, Out = 0;
    int FloatDeclared = 0, FloatOut = 0;   // sanity check of the measurement itself
    float Worst = 0.0f, WorstTolerance = 0.0f;
    for (int c = 0; c < CurveCount; ++c)
    {
        int const Dimension = (c & 1) ? 9 : 3;
        float const Tolerance = (c & 1) ? 0.001f : 0.01f;
        int const N = 10 + (int)(Random01() * 111.0f);

        std::vector<float> Samples(N * Dimension);
        for (int d = 0; d < Dimension; ++d)
        {
            float const A1 = Random01() * 2.0f, F1 = 0.2f + Random01() * 3.0f, P1 = Random01() * 6.28f;
            float const A2 = Random01() * 0.5f, F2 = 1.0f + Random01() * 6.0f, P2 = Random01() * 6.28f;
            for (int k = 0; k < N; ++k)
            {
                float const t = k * dT;
                Samples[k * Dimension + d] = A1 * std::sin(F1 * t + P1) + A2 * std::sin(F2 * t + P2);
            }
        }

        granny_compress_curve_parameters Params;
        memset(&Params, 0, sizeof(Params));
        Params.DesiredDegree = 2;
        Params.AllowDegreeReduction = false;
        Params.AllowReductionOnMissedTolerance = false;
        Params.ErrorTolerance = Tolerance;
        Params.PossibleCompressionTypes = Types;
        Params.PossibleCompressionTypesCount = 1;
        Params.ConstantCompressionType = GrannyCurveDataDaK32fC32fType;
        Params.IdentityCompressionType = GrannyCurveDataDaK32fC32fType;
        Params.IdentityVector = IdentityVector;

        bool Achieved = false;
        granny_curve2 *Curve = GrannyCompressCurve(
            Solver, GrannyBSplineSolverExtraDOFKnotZero | GrannyBSplineSolverForceEndpointAlignment,
            &Params, Samples.data(), Dimension, N, dT, &Achieved);
        if (!Curve) continue;

        bool const IsK8 = GrannyCurveGetDataTypeDefinition(Curve) == GrannyCurveDataDaK8uC8uType;
        bool const IsFloat = GrannyCurveGetDataTypeDefinition(Curve) == GrannyCurveDataDaK32fC32fType;
        if (Achieved && (IsK8 || IsFloat))
        {
            if (IsK8) ++Declared; else ++FloatDeclared;
            float const Duration = (N - 1) * dT;
            float MaxError = 0.0f;
            for (int k = 0; k < N; ++k)
            {
                float Value[16];
                GrannyEvaluateCurveAtT(Dimension, false, false, Curve, false, Duration, k * dT, Value, IdentityVector);
                float Squared = 0.0f;
                for (int d = 0; d < Dimension; ++d)
                {
                    float const Diff = Value[d] - Samples[k * Dimension + d];
                    Squared += Diff * Diff;
                }
                float const Error = std::sqrt(Squared);
                if (Error > MaxError) MaxError = Error;
            }
            if (MaxError > Tolerance * 1.0001f && IsFloat)
            {
                ++FloatOut;
            }
            else if (MaxError > Tolerance * 1.0001f)
            {
                ++Out;
                if (MaxError / Tolerance > Worst / (WorstTolerance > 0 ? WorstTolerance : 1))
                { Worst = MaxError; WorstTolerance = Tolerance; }
            }
        }
        GrannyFreeBuilderResult(Curve);
    }
    GrannyDeallocateBSplineSolver(Solver);

    std::printf("CompressCurve: %d DaK8uC8u curves declared within tolerance, %d of them out of it", Declared, Out);
    if (Out) std::printf(" (worst: error %g, tolerance %g)", Worst, WorstTolerance);
    std::printf("\n  check of the measurement: %d DaK32fC32f curves declared within tolerance, %d out of it\n",
                FloatDeclared, FloatOut);
    return Out == 0;
}

// ---------------------------------------------------------------------------

int main()
{
    bool const Ok = TestCompressCurve();
    std::printf("RESULT: %s\n", Ok ? "no defect" : "defect present");
    return Ok ? 0 : 1;
}
