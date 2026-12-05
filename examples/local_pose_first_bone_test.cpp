// granny-fixes: verification for localposefromworldpose-firstbone-fix.
//
// LocalPoseFromWorldPose and LocalPoseFromWorldPoseNoScale take a bone range
// [FirstBone, FirstBone + BoneCount). Unpatched Granny 2.9.12 also rewrites
// bones 0 .. FirstBone - 1.
//
// Test 1: two bones, only bone 1 requested; bone 0 carries a marker and must stay untouched.
// Test 2: 40 bones with generic world matrices (rotation, non-uniform and negative
//         scale, shear, translation) and 200 random ranges. Bones inside the range
//         must equal a full call (FirstBone = 0) bit for bit; bones outside must keep
//         their marker. The fingerprint of the full call must not change with the fix.
//
// Exit code: 0 = fixed, 1 = defect present.
#include <cstdio>
#include <cstring>
#include <cstdint>
#include "granny.h"

typedef void (*from_world_fn)(granny_skeleton const *, granny_local_pose *, granny_world_pose const *,
                              granny_real32 const *, granny_int32x, granny_int32x);

static uint32_t Seed = 12345u;
static float RandomFloat(float a, float b) { Seed = Seed * 1664525u + 1013904223u; return a + (b - a) * ((Seed >> 8) / 16777216.0f); }
static int RandomInt(int n) { Seed = Seed * 1664525u + 1013904223u; return (int)((Seed >> 8) % (uint32_t)n); }
static uint64_t Fnv1a(const void *p, size_t n) { const unsigned char *c = (const unsigned char *)p; uint64_t h = 1469598103934665603ull; for (size_t i = 0; i < n; i++) { h ^= c[i]; h *= 1099511628211ull; } return h; }

static bool TwoBoneTest(from_world_fn Fn, const char *Name)
{
  granny_bone Bones[2] = {};
  Bones[0].Name = "root";
  Bones[0].ParentIndex = -1;
  GrannyMakeIdentity(&Bones[0].LocalTransform);
  Bones[1] = Bones[0];
  Bones[1].Name = "child";
  Bones[1].ParentIndex = 0;
  granny_skeleton Skeleton = {};
  Skeleton.Name = "s";
  Skeleton.BoneCount = 2;
  Skeleton.Bones = Bones;
  granny_world_pose *World = GrannyNewWorldPose(2);
  granny_local_pose *Local = GrannyNewLocalPose(2);
  const float M[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 5, 6, 7, 1};
  memcpy(GrannyGetWorldPose4x4(World, 0), M, 64);
  memcpy(GrannyGetWorldPose4x4(World, 1), M, 64);
  granny_transform Marker;
  GrannyMakeIdentity(&Marker);
  Marker.Position[0] = 123.0f;
  Marker.Flags = GrannyHasPosition;
  *GrannyGetLocalPoseTransform(Local, 0) = Marker;
  Fn(&Skeleton, Local, World, NULL, 1, 1);
  const granny_transform *T0 = GrannyGetLocalPoseTransform(Local, 0);
  const bool Ok = memcmp(T0, &Marker, sizeof(Marker)) == 0;
  printf("%s(FirstBone=1, BoneCount=1): bone 0 %s (Position %.1f %.1f %.1f, expected 123.0 0.0 0.0)\n",
         Name, Ok ? "untouched" : "OVERWRITTEN", T0->Position[0], T0->Position[1], T0->Position[2]);
  GrannyFreeLocalPose(Local);
  GrannyFreeWorldPose(World);
  return Ok;
}

static bool RangeTest(from_world_fn Fn, const char *Name)
{
  enum { N = 40 };
  static granny_bone Bones[N];
  static char Names[N][8];
  Seed = 12345u;
  for (int i = 0; i < N; i++) {
    memset(&Bones[i], 0, sizeof(Bones[i]));
    snprintf(Names[i], 8, "b%d", i);
    Bones[i].Name = Names[i];
    Bones[i].ParentIndex = (i == 0 || i == 17) ? -1 : RandomInt(i);
    GrannyMakeIdentity(&Bones[i].LocalTransform);
  }
  granny_skeleton Skeleton = {};
  Skeleton.Name = "s";
  Skeleton.BoneCount = N;
  Skeleton.Bones = Bones;
  granny_world_pose *World = GrannyNewWorldPose(N);
  for (int i = 0; i < N; i++) {
    float *m = GrannyGetWorldPose4x4(World, i);
    for (int r = 0; r < 3; r++) { for (int c = 0; c < 3; c++) m[r * 4 + c] = RandomFloat(-2, 2); m[r * 4 + 3] = 0; }
    if (i % 5 == 0) { for (int c = 0; c < 3; c++) m[c] = -m[c]; }  // negative determinant
    m[12] = RandomFloat(-10, 10); m[13] = RandomFloat(-10, 10); m[14] = RandomFloat(-10, 10); m[15] = 1;
  }
  granny_local_pose *Full = GrannyNewLocalPose(N);
  Fn(&Skeleton, Full, World, NULL, 0, N);
  uint64_t Fingerprint = 0;
  for (int i = 0; i < N; i++) Fingerprint ^= Fnv1a(GrannyGetLocalPoseTransform(Full, i), sizeof(granny_transform)) + 0x9e3779b97f4a7c15ull * (uint64_t)i;
  int InsideEqual = 0, InsideDifferent = 0, OutsideUntouched = 0, OutsideOverwritten = 0, DamagedCalls = 0;
  granny_local_pose *Local = GrannyNewLocalPose(N);
  for (int k = 0; k < 200; k++) {
    const int First = RandomInt(N), Count = 1 + RandomInt(N - First);
    granny_transform Marker;
    GrannyMakeIdentity(&Marker);
    Marker.Flags = GrannyHasPosition;
    for (int i = 0; i < N; i++) { Marker.Position[0] = 1000.0f + i; *GrannyGetLocalPoseTransform(Local, i) = Marker; }
    Fn(&Skeleton, Local, World, NULL, First, Count);
    bool Damaged = false;
    for (int i = 0; i < N; i++) {
      const granny_transform *T = GrannyGetLocalPoseTransform(Local, i);
      if (i >= First && i < First + Count) {
        if (memcmp(T, GrannyGetLocalPoseTransform(Full, i), sizeof(granny_transform)) == 0) InsideEqual++; else InsideDifferent++;
      }
      else {
        Marker.Position[0] = 1000.0f + i;
        if (memcmp(T, &Marker, sizeof(Marker)) == 0) OutsideUntouched++; else { OutsideOverwritten++; Damaged = true; }
      }
    }
    DamagedCalls += Damaged ? 1 : 0;
  }
  printf("%s: full call fingerprint %016llx; 200 ranges: inside equal %d, different %d; outside untouched %d, overwritten %d; calls with overwritten bones %d\n",
         Name, (unsigned long long)Fingerprint, InsideEqual, InsideDifferent, OutsideUntouched, OutsideOverwritten, DamagedCalls);
  GrannyFreeLocalPose(Local);
  GrannyFreeLocalPose(Full);
  GrannyFreeWorldPose(World);
  return InsideDifferent == 0 && OutsideOverwritten == 0;
}

int main()
{
  bool Ok = true;
  Ok &= TwoBoneTest(GrannyLocalPoseFromWorldPose, "LocalPoseFromWorldPose");
  Ok &= TwoBoneTest(GrannyLocalPoseFromWorldPoseNoScale, "LocalPoseFromWorldPoseNoScale");
  Ok &= RangeTest(GrannyLocalPoseFromWorldPose, "LocalPoseFromWorldPose");
  Ok &= RangeTest(GrannyLocalPoseFromWorldPoseNoScale, "LocalPoseFromWorldPoseNoScale");
  printf("%s\n", Ok ? "PASS: only the requested bones were written" : "FAIL: bones outside [FirstBone, FirstBone + BoneCount) were overwritten");
  return Ok ? 0 : 1;
}
