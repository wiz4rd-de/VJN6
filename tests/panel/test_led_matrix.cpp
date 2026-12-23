// AC-P4.1: the LED display and the button LEDs against a golden matrix derived by hand from SPEC §5.2
// (button LEDs) and §5.3 (LED states, priority: LED message -> WRITE blink -> slot display;
// decimal points = EDITED except during a message; slots 57-128 blank; Manual `--`).
//
// Each row starts from the v3.1 first-run state (useV31BankLayout: slot 1 INIT, slots 2-9 the original
// patches, CLEAN, pending bank 1, memory protect on) , applies its steps and
// expects:
//   text  the two LED characters ("  " = blank), dp (decimal points), blink (digits blink), msg;
//   lit   every lit button LED, nothing else; blnk  every blinking button LED, nothing else.
// Button LED names: PULSE SAW SUB CHI CHII PORTA HOLD ARP BANK1-5 PATCH1-8 MANUAL WRITE LFOTRIG.
// The INIT patch lights SAW and SUB.
//
// Steps (separated by ';'): patch N | bank N | bank+ N (Shift+click) | manual | write |
// hold | arp | porta | lfotrig | pulse | sub | chorusI | chorusII |
// chorusI+ | chorusII+ (Shift+click) | chorusOff | edit (panel slider: RES) | select N (bank-manager double-click) | set FIELD V (host write) |
// hostperf NAME V | protect on|off | msg Pr|Er|rc|ok|rE | rx31 | rx30 PP | wait MS.
#include <catch2/catch_test_macros.hpp>
#include <map>
#include <sstream>

#include "util/core_helpers.h"

using namespace vjn6;
using namespace vjn6::test;

namespace {
struct Row {
  const char* name;
  const char* steps;
  const char* text;
  bool dp, blink;
  const char* msg;  // "" or Pr Er rc ok rE
  const char* lit;
  const char* blnk;
};

// clang-format off
const Row kMatrix[] = {
  {"first run: slot 1", "", "11", false, false, "", "SAW SUB BANK1 PATCH1", ""},
  {"slot 2 (BRASS: chorus I)", "patch 2", "12", false, false, "", "SAW SUB CHI BANK1 PATCH2", ""},
  {"slot 23 via BANK 3, PATCH 7", "bank 3; patch 7", "37", false, false, "", "SAW SUB BANK3 PATCH7", ""},
  {"bank 6 = BANK 1+5: slot 42", "bank 1; bank+ 5; patch 2", "62", false, false, "", "SAW SUB BANK1 BANK5 PATCH2", ""},
  {"bank 7 = BANK 2+5: slot 56", "bank 2; bank+ 5; patch 8", "78", false, false, "", "SAW SUB BANK2 BANK5 PATCH8", ""},
  {"bank 7 from BANK 5 lit: slot 49", "bank 5; bank+ 2; patch 1", "71", false, false, "", "SAW SUB BANK2 BANK5 PATCH1", ""},
  {"Shift+click without a lit partner = plain click", "bank 3; bank+ 5", "11", false, false, "", "SAW SUB BANK5", ""},
  {"current slot 73: digits blank, pending bank 1", "select 73", "  ", false, false, "", "SAW SUB BANK1", ""},
  {"slot 73 with WRITE armed", "select 73; write", "  ", false, true, "", "SAW SUB BANK1", "WRITE"},
  {"slot 73 EDITED", "select 73; edit", "  ", true, false, "", "SAW SUB BANK1", ""},
  {"pending bank differs from the current slot's", "bank 3", "11", false, false, "", "SAW SUB BANK3", ""},
  {"Manual", "manual", "--", false, false, "", "SAW SUB BANK1 MANUAL", ""},
  {"EDITED", "edit", "11", true, false, "", "SAW SUB BANK1 PATCH1", ""},
  {"Manual + EDITED", "manual; edit", "--", true, false, "", "SAW SUB BANK1 MANUAL", ""},
  {"WRITE armed", "write", "11", false, true, "", "SAW SUB BANK1 PATCH1", "WRITE"},
  {"WRITE armed + EDITED", "edit; write", "11", true, true, "", "SAW SUB BANK1 PATCH1", "WRITE"},
  {"Manual + WRITE armed", "manual; write", "--", false, true, "", "SAW SUB BANK1 MANUAL", "WRITE"},
  {"WRITE armed, then BANK 2: still armed", "write; bank 2", "11", false, true, "", "SAW SUB BANK2", "WRITE"},
  {"WRITE twice: cancelled", "write; write", "11", false, false, "", "SAW SUB BANK1 PATCH1", ""},
  {"Pr (WRITE under protect) hides the decimal points", "edit; write; patch 5", "Pr", false, false, "Pr", "SAW SUB BANK1 PATCH1", ""},
  {"Pr ends: EDITED slot display returns", "edit; write; patch 5; wait 2100", "11", true, false, "", "SAW SUB BANK1 PATCH1", ""},
  {"ok", "protect off; write; patch 5", "ok", false, false, "ok", "SAW SUB BANK1 PATCH5", ""},
  {"ok ends: slot 5", "protect off; write; patch 5; wait 2100", "15", false, false, "", "SAW SUB BANK1 PATCH5", ""},
  {"rc (F0 41 31 -> Manual)", "rx31", "rc", false, false, "rc", "SAW SUB BANK1 MANUAL", ""},
  {"rc ends: --", "rx31; wait 2100", "--", false, false, "", "SAW SUB BANK1 MANUAL", ""},
  {"F0 41 30 -> Manual, rc", "rx30 9", "rc", false, false, "rc", "SAW SUB BANK1 MANUAL", ""},
  {"Er over the WRITE blink", "write; msg Er", "Er", false, false, "Er", "SAW SUB BANK1 PATCH1", "WRITE"},
  {"Er ends: WRITE blink returns", "write; msg Er; wait 2100", "11", false, true, "", "SAW SUB BANK1 PATCH1", "WRITE"},
  {"Er while EDITED", "edit; msg Er", "Er", false, false, "Er", "SAW SUB BANK1 PATCH1", ""},
  {"Er in Manual", "manual; msg Er", "Er", false, false, "Er", "SAW SUB BANK1 MANUAL", ""},
  {"Er on slot 73", "select 73; msg Er", "Er", false, false, "Er", "SAW SUB BANK1", ""},
  {"rE", "msg rE", "rE", false, false, "rE", "SAW SUB BANK1 PATCH1", ""},
  {"a new message replaces the current one", "msg Er; msg Pr", "Pr", false, false, "Pr", "SAW SUB BANK1 PATCH1", ""},
  {"PULSE, chorus II, HOLD, ARP, LFO TRIG held", "pulse; chorusII; hold; arp; lfotrig", "11", true, false, "",
   "PULSE SAW SUB CHII HOLD ARP LFOTRIG BANK1 PATCH1", ""},
  {"chorus I+II (II, then Shift+click I), SUB off", "chorusII; chorusI+; sub", "11", true, false, "", "SAW CHI CHII BANK1 PATCH1", ""},
  {"chorus radio: I then II lights II only", "chorusI; chorusII", "11", true, false, "", "SAW SUB CHII BANK1 PATCH1", ""},
  {"chorus OFF button has no LED", "chorusII; chorusOff", "11", true, false, "", "SAW SUB BANK1 PATCH1", ""},
  {"a plain click from I+II selects that mode", "chorusI; chorusII+; chorusI", "11", true, false, "", "SAW SUB CHI BANK1 PATCH1", ""},
  {"PORTAMENTO", "porta", "11", false, false, "", "SAW SUB PORTA BANK1 PATCH1", ""},
  {"unused settings set by the host are not shown", "hostperf keytranspose 5; hostperf keymode 2", "11", false, false, "",
   "SAW SUB BANK1 PATCH1", ""},
  {"a stored range lights no LED", "set W0 5", "11", true, false, "", "SAW SUB BANK1 PATCH1", ""},
};
// clang-format on

int ledBit(const std::string& n) {
  static const std::map<std::string, int> m = {
      {"PULSE", L_PULSE}, {"SAW", L_SAW},   {"SUB", L_SUB},       {"CHI", L_CHORUS_I}, {"CHII", L_CHORUS_II},
      {"PORTA", L_PORTA}, {"HOLD", L_HOLD}, {"ARP", L_ARP},       {"MANUAL", L_MANUAL}, {"WRITE", L_WRITE},
      {"LFOTRIG", L_LFO_TRIG}};
  auto it = m.find(n);
  if (it != m.end()) return it->second;
  if (n.rfind("BANK", 0) == 0) return L_BANK1 + std::stoi(n.substr(4)) - 1;
  if (n.rfind("PATCH", 0) == 0) return L_PATCH1 + std::stoi(n.substr(5)) - 1;
  FAIL("unknown LED " << n);
  return 0;
}
uint64_t bits(const std::string& s) {
  std::istringstream in(s);
  std::string t;
  uint64_t b = 0;
  while (in >> t) b |= 1ull << ledBit(t);
  return b;
}
std::string names(uint64_t b) {
  static const char* n[L_COUNT] = {"PULSE", "SAW", "SUB", "CHI", "CHII", "PORTA", "HOLD", "ARP",
                                   "BANK1", "BANK2", "BANK3", "BANK4", "BANK5",
                                   "PATCH1", "PATCH2", "PATCH3", "PATCH4", "PATCH5", "PATCH6", "PATCH7", "PATCH8",
                                   "MANUAL", "WRITE", "LFOTRIG"};
  std::string s;
  for (int i = 0; i < L_COUNT; ++i)
    if (b & (1ull << i)) s += std::string(s.empty() ? "" : " ") + n[i];
  return s;
}
LedMessage msgOf(const std::string& s) {
  if (s == "Pr") return LedMessage::Protected;
  if (s == "Er") return LedMessage::Format;
  if (s == "rc") return LedMessage::Received;
  if (s == "ok") return LedMessage::WriteOk;
  if (s == "rE") return LedMessage::Reset;
  return LedMessage::None;
}

void runStep(Rig& r, const std::string& step) {
  std::istringstream in(step);
  std::string op, a, b;
  in >> op >> a >> b;
  auto press = [&](Button bt, int i = 0, bool shift = false) { r.apply(Command::press(bt, i, shift)); };
  if (op.empty()) return;
  if (op == "patch") press(Button::PatchBtn, std::stoi(a));
  else if (op == "bank") press(Button::Bank, std::stoi(a));
  else if (op == "bank+") press(Button::Bank, std::stoi(a), true);
  else if (op == "manual") press(Button::Manual);
  else if (op == "write") press(Button::Write);
  else if (op == "hold") press(Button::Hold);
  else if (op == "arp") press(Button::ArpOn);
  else if (op == "porta") press(Button::Portamento);
  else if (op == "lfotrig") press(Button::LfoTrig);
  else if (op == "pulse") press(Button::Pulse);
  else if (op == "sub") press(Button::Sub);
  else if (op == "chorusI") press(Button::ChorusI);
  else if (op == "chorusII") press(Button::ChorusII);
  else if (op == "chorusOff") press(Button::ChorusOff);
  else if (op == "chorusI+") press(Button::ChorusI, 0, true);
  else if (op == "chorusII+") press(Button::ChorusII, 0, true);
  else if (op == "edit") r.apply(Command::setField(B_VCF_RES, r.st().edit.v[B_VCF_RES] + 10, Source::Panel));
  else if (op == "select") r.apply(Command::selectSlot(std::stoi(a), Source::Overlay));
  else if (op == "set") r.apply(Command::setField((a[0] == 'W' ? kNumSliders : 0) + std::stoi(a.substr(1)), std::stoi(b), Source::Host));
  else if (op == "hostperf") {
    const int p = a == "keytranspose" ? P_KEY_TRANSPOSE : a == "porta" ? P_PORTA_ON : a == "keymode" ? P_KEY_MODE
                : a == "hold" ? P_HOLD : P_ARP_ON;
    r.apply(Command::setPerf(p, std::stoi(b), Source::Host));
  } else if (op == "protect") r.apply(Command::setPerf(P_PROTECT, a == "on" ? 1 : 0, Source::Overlay));
  else if (op == "msg") r.apply(messageCmd(msgOf(a)));
  else if (op == "rx31") {
    r.sysex(dumpMsg(0x31, 0, 0, initPatch()));
    settle(r);
  } else if (op == "rx30") {
    r.sysex(dumpMsg(0x30, 0, std::stoi(a), initPatch()));
    settle(r);
  } else if (op == "wait") {
    r.skip(48L * std::stoi(a));
  } else {
    FAIL("unknown step " << op);
  }
}
}  // namespace

TEST_CASE("AC-P4.1 LED, decimal points and button LEDs match the hand-derived golden matrix", "[panel]") {
  for (const Row& row : kMatrix) {
    INFO("row: " << row.name << "  steps: " << row.steps);
    Rig r(48000.0);
    useV31BankLayout(r);
    r.toBoundary();
    std::istringstream in(row.steps);
    std::string step;
    while (std::getline(in, step, ';')) runStep(r, step);
    const LedState L = r.core().led();
    CHECK(std::string(L.text, 2) == row.text);
    CHECK(L.dp == row.dp);
    CHECK(L.blink == row.blink);
    CHECK(L.message == msgOf(row.msg));
    uint64_t blinkBits = 0;
    const uint64_t litBits = r.core().buttonLeds(&blinkBits);
    CHECK(names(litBits) == names(bits(row.lit)));
    CHECK(names(blinkBits) == names(bits(row.blnk)));
    // the published snapshot (what the UI shows) carries the same values
    r.skip(1);
    Snapshot s;
    r.inst->snapshot(s);
    CHECK(std::string(s.led.text, 2) == row.text);
    CHECK(s.led.dp == row.dp);
    CHECK(s.led.blink == row.blink);
    CHECK(s.led.message == msgOf(row.msg));
    CHECK(names(s.buttonLeds) == names(bits(row.lit)));
    CHECK(names(s.buttonBlink) == names(bits(row.blnk)));
  }
}
