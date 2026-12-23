// AC-P5.1 (core part): VCA LEVEL is a centre-zero slider (v3.2 C-4). The panel v, the typed
// entry and the host string show it; the byte, the gain law and the tooltip's dB are unchanged.
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <string>

#include "util/analysis.h"
#include "util/harness.h"
#include "vjn6/display.h"

using namespace vjn6;
using namespace vjn6::test;

TEST_CASE("AC-P5.1 VCA LEVEL shows -5.0 / 0.0 / +5.0 on panel and host, dB unchanged", "[panel][P5]") {
  struct Case {
    int byte;
    const char *v, *db;
  };
  const Patch p = initPatch();
  for (const Case& c : {Case{0, "-5.0", "-inf dB"}, Case{64, "0.0", "-6.0 dB"},
                        Case{127, "+5.0", "+0.0 dB"}, Case{38, "-2.0", "-10.5 dB"},
                        Case{63, "0.0", "-6.1 dB"}, Case{65, "+0.1", "-5.8 dB"}}) {
    INFO("byte " << c.byte);
    CHECK(display::fieldV(B_VCA_LEVEL, c.byte) == c.v);
    CHECK(display::hostValueString(B_VCA_LEVEL, c.byte) == c.v);    // R-P6
    CHECK(display::fieldEngineValue(B_VCA_LEVEL, c.byte, p) == c.db);  // the law is unchanged
  }
  // every other slider shows byte/12.7
  for (int f = 0; f < kNumSliders; ++f) {
    if (f == B_VCA_LEVEL) continue;
    for (int b = 0; b <= 127; ++b) {
      CHECK(display::fieldV(f, b) == display::sliderV(b));
    }
  }
  // every byte: the shown v typed back commits a byte that shows the same v; never "-0.0"
  for (int b = 0; b <= 127; ++b) {
    const std::string v = display::fieldV(B_VCA_LEVEL, b);
    INFO("byte " << b << " " << v);
    CHECK(v != "-0.0");
    CHECK(v != "+0.0");
    int back = -1;
    REQUIRE(display::hostValueFromString(B_VCA_LEVEL, v, back));
    CHECK(display::fieldV(B_VCA_LEVEL, back) == v);
  }
}

TEST_CASE("AC-U1.1 (core part) VCA LEVEL typed entry commits round((v + 5) x 12.7), clamped", "[panel][U1]") {
  CHECK(display::fieldByteFromV(B_VCA_LEVEL, -2.0) == 38);
  CHECK(display::fieldByteFromV(B_VCA_LEVEL, 5.0) == 127);
  CHECK(display::fieldByteFromV(B_VCA_LEVEL, 9.0) == 127);
  CHECK(display::fieldByteFromV(B_VCA_LEVEL, -9.0) == 0);
  CHECK(display::fieldByteFromV(B_VCA_LEVEL, 0.0) == 64);   // 63.5 -> floor(64.0)
  CHECK(display::fieldByteFromV(B_VCA_LEVEL, -5.0) == 0);
  int v = -1;
  REQUIRE(display::hostValueFromString(B_VCA_LEVEL, "-2", v));
  CHECK(v == 38);
  REQUIRE(display::hostValueFromString(B_VCA_LEVEL, "+5", v));
  CHECK(v == 127);
  REQUIRE(display::hostValueFromString(B_VCA_LEVEL, "9", v));
  CHECK(v == 127);
  // the other sliders parse as before
  REQUIRE(display::hostValueFromString(B_VCF_FREQ, "-2", v));
  CHECK(v == 0);
  REQUIRE(display::hostValueFromString(B_VCF_FREQ, "5.0", v));
  CHECK(v == 64);
}

TEST_CASE("AC-P5.1 VCA LEVEL gain law unchanged: byte 64 is 0.504 of byte 127, byte 0 is silent", "[panel][P5][engine]") {
  double pk[3] = {};
  const int bytes[3] = {127, 64, 0};
  for (int i = 0; i < 3; ++i) {
    Rig r(48000.0, 2);
    r.testPatch();
    r.st().edit.v[B_VCA_LEVEL] = static_cast<uint8_t>(bytes[i]);
    r.toBoundary();
    r.noteOn(60);
    r.skip(24000);
    const Stereo s = r.render(24000);
    pk[i] = peakAbs(s.L);
  }
  INFO("peaks " << pk[0] << " " << pk[1] << " " << pk[2]);
  CHECK(std::fabs(pk[1] / pk[0] - 64.0 / 127.0) < 1e-3);
  CHECK(pk[2] < 1e-9);  // -5 = silent (gain 0)
}
