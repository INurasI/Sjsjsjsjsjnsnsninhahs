// Host check of the GPU classification.
//
// The vendor decides the profile: the present mode the presenter asks for
// and the limits the texture cache gets. A GPU that lands in the wrong
// group gets the wrong tuning, and nothing inside the game shows the
// mistake.
//
// The strings below are the ones real drivers report, so this is the place
// where "Mali-G57 MC2" and "Immortalis-G715" have to land in the same group.
//
// This file is built by native/tests/CMakeLists.txt on the host.

#include "minininjas_gpu_classify.h"

#include <cstdio>
#include <string>

namespace {

int failures = 0;

#define CHECK(cond)                                             \
  do {                                                          \
    if (!(cond)) {                                              \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                               \
    }                                                           \
  } while (0)

using minininjas::gpu::ClassifyVendor;
using minininjas::gpu::ProfileName;
using minininjas::gpu::Vendor;

void Expect(const char* renderer, const char* vendor, Vendor expected,
            const char* expected_profile) {
  bool software = false;
  const auto got = ClassifyVendor(renderer, vendor, &software);
  if (got != expected) {
    std::printf("FAIL \"%s\" / \"%s\": expected a different group\n", renderer, vendor);
    ++failures;
    return;
  }
  if (std::string(ProfileName(got)) != expected_profile) {
    std::printf("FAIL \"%s\": expected profile %s, got %s\n", renderer, expected_profile,
                ProfileName(got));
    ++failures;
  }
}

}  // namespace

int main() {
  // Qualcomm.
  Expect("Adreno (TM) 740", "Qualcomm", Vendor::kAdreno, "adreno");
  Expect("Adreno (TM) 650", "Qualcomm", Vendor::kAdreno, "adreno");
  Expect("Adreno (TM) 512", "Qualcomm", Vendor::kAdreno, "adreno");
  Expect("Adreno (TM) 306", "Qualcomm", Vendor::kAdreno, "adreno");

  // Arm and MediaTek.
  Expect("Mali-G57 MC2", "ARM", Vendor::kMali, "mali");
  Expect("Mali-G78", "ARM", Vendor::kMali, "mali");
  Expect("Mali-G610 MC6", "ARM", Vendor::kMali, "mali");
  Expect("Mali-T880", "ARM", Vendor::kMali, "mali");
  Expect("Immortalis-G715", "ARM", Vendor::kMali, "mali");
  Expect("Immortalis-G710", "ARM", Vendor::kMali, "mali");

  // HiSilicon and Huawei.
  Expect("Mali-G76 MP12", "HiSilicon", Vendor::kMali, "mali");
  Expect("Maleoon 910", "Huawei", Vendor::kHelio, "helio");
  Expect("Kirin 9000", "Huawei", Vendor::kHelio, "helio");
  Expect("Kirin 990", "Huawei", Vendor::kHelio, "helio");

  // Anything else gets the generic profile.
  Expect("PowerVR Rogue GE8320", "Imagination Technologies", Vendor::kOther, "generic");
  Expect("Apple GPU", "Apple", Vendor::kOther, "generic");

  // A software rasterizer is called out separately: the launcher has to say
  // that the game will not run at any speed.
  {
    bool software = false;
    ClassifyVendor("SwiftShader Device", "Google", &software);
    CHECK(software == true);
    ClassifyVendor("llvmpipe (LLVM 15.0.7, 256 bits)", "Mesa/X.org", &software);
    CHECK(software == true);
    ClassifyVendor("Android Emulator", "Google Inc.", &software);
    CHECK(software == true);
    ClassifyVendor("Adreno (TM) 740", "Qualcomm", &software);
    CHECK(software == false);
  }

  // The name is matched whatever its case.
  {
    bool software = false;
    CHECK(ClassifyVendor("ADreno (TM) 740", "QUALCOMM", &software) == Vendor::kAdreno);
    CHECK(ClassifyVendor("mali-g57", "arm", &software) == Vendor::kMali);
  }

  // An empty string is not a GPU: it gets the generic profile, and it is not
  // called a software rasterizer either.
  {
    bool software = false;
    CHECK(ClassifyVendor("", "", &software) == Vendor::kOther);
    CHECK(software == false);
  }

  if (failures == 0) {
    std::printf("gpu classification: all checks passed\n");
    return 0;
  }
  std::printf("gpu classification: %d check(s) failed\n", failures);
  return 1;
}
