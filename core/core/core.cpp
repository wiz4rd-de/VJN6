#include "core/core.h"

#include <cmath>
#include <cstring>

#include "sysex/sysex.h"

namespace vjn6 {

namespace {
Origin originOf(Source s) {
  switch (s) {
    case Source::Panel: return Origin::Panel;
    case Source::Overlay: return Origin::Overlay;
    case Source::Keyboard: return Origin::Keyboard;
    case Source::Host: return Origin::Host;
    default: return Origin::System;
  }
}
int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
int three(int v) { return v <= 42 ? 0 : (v <= 85 ? 1 : 2); }  // 0-42 / 43-85 / 86-127
}  // namespace

Core::Core(double fs, int maxBlock) : fs_(fs), maxBlock_(maxBlock < 1 ? 1 : maxBlock) {
  pending_.reset(new Pending[kPendingCap]);
  for (auto& b : bulks_) b.reset(new Bulk());
  firstRunState(st_, kbdPlayDefault_);
  engine_.allocate(maxBlock_);
  prepare(fs, maxBlock_);
}

void Core::setKeyboardPlayDefault(bool on) {
  kbdPlayDefault_ = on;
  st_.settings.v[S_KBD_PLAY] = on ? 1 : 0;
  dirty_ = true;
  publishSnapshot();
}

void Core::prepare(double fs, int maxBlock) {
  fs_ = fs;
  if (maxBlock > maxBlock_) {
    maxBlock_ = maxBlock;
    engine_.allocate(maxBlock_);
  }
  engine_.prepare(fs, &st_.edit, &st_.perf, &st_.settings);
  engine_.holdChanged(st_.perf.v[P_HOLD] != 0);
  latency_.store(engine_.latencySamples(), std::memory_order_relaxed);
  pendHead_ = pendCount_ = 0;
  for (auto& p : parsers_) p.reset();
  writeArmed_ = false;
  if (msg_ != LedMessage::None) msgEnd_ = static_cast<int64_t>(2.0 * fs_);
  lever_ = 0.0;
  leverDragging_ = false;
  trigPanel_ = trigKey_ = trigMidi_ = false;
  pedalMidi_ = pedalKey_ = false;
  std::memset(kbdNotes_, 0, sizeof kbdNotes_);
  dirty_ = true;
  publishSnapshot();
}

int Core::acquireBulk() {
  for (int i = 0; i < kBulkCount; ++i) {
    int expected = 0;
    if (bulks_[i]->busy.compare_exchange_strong(expected, 1)) {
      bulks_[i]->clear();
      return i;
    }
  }
  return -1;
}

void Core::snapshot(Snapshot& out) const {
  std::lock_guard<std::mutex> lock(readMutex_);
  snap_.update();
  out = snap_.front();
}

// ------------------------------------------------------------------------------------------------
// timeline

void Core::enqueuePending(const Pending& p) {
  if (pendCount_ >= kPendingCap) {
    ++dropped_;
    return;
  }
  // insert keeping (pos, seq) order; usually an append
  int i = pendCount_;
  while (i > 0) {
    const Pending& prev = pending_[(pendHead_ + i - 1) % kPendingCap];
    if (prev.pos <= p.pos) break;
    pending_[(pendHead_ + i) % kPendingCap] = prev;
    --i;
  }
  pending_[(pendHead_ + i) % kPendingCap] = p;
  ++pendCount_;
}

void Core::applyPendingUpTo(int64_t pos) {
  while (pendCount_ > 0) {
    Pending& p = pending_[pendHead_];
    if (p.pos > pos) break;
    const Pending cur = p;
    pendHead_ = (pendHead_ + 1) % kPendingCap;
    --pendCount_;
    if (cur.isMidi) {
      handleMidi(cur.msg, cur.len, cur.port);
    } else {
      handleCommand(cur.cmd);
    }
  }
}

void Core::midi(const uint8_t* bytes, int len, int sampleOffset) {
  if (!bytes || len <= 0) return;
  const int64_t pos = engine_.now() + (sampleOffset < 0 ? 0 : sampleOffset);
  parsers_[0].feed(bytes, len, [&](const uint8_t* m, int n) {
    Pending p;
    p.pos = pos;
    p.seq = seq_++;
    p.isMidi = true;
    p.port = 0;
    p.len = static_cast<uint8_t>(n);
    std::memcpy(p.msg, m, static_cast<std::size_t>(n));
    enqueuePending(p);
  });
}

void Core::hostParam(int index, int value, int sampleOffset) {
  Pending p;
  p.pos = engine_.now() + (sampleOffset < 0 ? 0 : sampleOffset);
  p.seq = seq_++;
  p.isMidi = false;
  if (index < kNumFields) {
    p.cmd = Command::setField(index, value, Source::Host);
  } else if (index < kNumFields + kNumHostPerf) {
    p.cmd = Command::setPerf(index - kNumFields, value, Source::Host);
  } else if (index == kNumFields + kNumHostPerf) {
    p.cmd = Command::setPerf(P_TUNE, value, Source::Host);
  } else if (index == kNumFields + kNumHostPerf + 1) {
    p.cmd = Command::hostBassBoost(value != 0);
  } else {
    return;
  }
  enqueuePending(p);
}

void Core::applyNow(const Command& c) { handleCommand(c); }

void Core::render(float* L, float* R, int n) {
  if (n <= 0 || !L || !R) return;
  {
    Command c;
    const int64_t now = engine_.now();
    while (cmdQ_.pop(c)) {
      Pending p;
      p.pos = now;
      p.seq = seq_++;
      p.isMidi = false;
      p.cmd = c;
      enqueuePending(p);
    }
  }
  int done = 0;
  while (done < n) {
    const int chunk = (n - done) < maxBlock_ ? (n - done) : maxBlock_;
    const int64_t start = engine_.now();
    const int64_t end = start + chunk;
    while (engine_.now() < end) {
      const int64_t t = engine_.now();
      if (t == engine_.nextBoundary()) {
        applyPendingUpTo(t);
        if (msg_ != LedMessage::None && t >= msgEnd_) {
          msg_ = LedMessage::None;
          dirty_ = true;
        }
        engine_.controlStep();
      }
      if (engine_.nextArpEvent() == t) engine_.arpEvent();
      int64_t segEnd = end;
      if (engine_.nextBoundary() < segEnd) segEnd = engine_.nextBoundary();
      const int64_t arp = engine_.nextArpEvent();
      if (arp > t && arp < segEnd) segEnd = arp;
      const int off = done + static_cast<int>(t - start);
      engine_.renderSegment(L + off, R + off, static_cast<int>(segEnd - t));
    }
    done += chunk;
  }
  if (stateDirty_) {
    stateDirty_ = false;
    Event e;
    e.type = EventType::StateDirty;
    emit(e);
  }
  if (dirty_) publishSnapshot();
}

// ------------------------------------------------------------------------------------------------
// commands

void Core::cancelArming() {
  if (!writeArmed_) return;
  writeArmed_ = false;
  dirty_ = true;
}

void Core::handleCommand(const Command& c) {
  const bool panel = c.src == Source::Panel;
  const Origin o = originOf(c.src);
  if (panel && msg_ != LedMessage::None && c.type != CommandType::Release && c.type != CommandType::Gesture) {
    msg_ = LedMessage::None;  // any panel input dismisses a message, then acts (§5.4)
    dirty_ = true;
  }
  switch (c.type) {
    case CommandType::SetField: {
      if (c.a >= kNumFields) return;
      if (c.src == Source::Host && c.a == W_HPF) {
        // s_hpf reads 0 while the boost is on, and s_hpf_boost off leaves positions 0-3 alone (§4.8)
        const bool boosted = st_.edit.v[W_HPF] == kHpfBassBoost;
        const bool fromBoostParam = (c.flags & Command::kFromBoostParam) != 0;
        if (c.i == 0 && boosted != fromBoostParam) return;
      }
      if (panel) cancelArming();
      setField(c.a, c.i, o);
      return;
    }
    case CommandType::SetPerf: {
      if (c.a >= P_COUNT) return;
      if (panel) cancelArming();
      setPerf(c.a, c.i, o);
      return;
    }
    case CommandType::SetSetting: {
      if (c.a >= S_COUNT) return;
      if (panel) cancelArming();
      setSetting(c.a, c.i, o);
      return;
    }
    case CommandType::Press: {
      const Button bt = static_cast<Button>(c.a);
      const int idx = c.b;
      const bool shift = (c.flags & 1) != 0;
      const bool bankLike = bt == Button::Bank || bt == Button::PatchBtn;
      if (panel && bt != Button::Write && !bankLike) cancelArming();
      const Patch& e = st_.edit;
      auto eff = [&](int f) { return sysex::eff(e, f); };
      switch (bt) {
        case Button::Pulse: setField(W_PULSE, eff(W_PULSE) ? 0 : 1, o); return;
        case Button::Saw: setField(W_SAW, eff(W_SAW) ? 0 : 1, o); return;
        case Button::Sub:
          setField(W_SUB, eff(W_SUB) ? 0 : 1, o);
          return;
        case Button::ChorusOff:  // OFF, I, II are radio buttons (§5.2)
          setField(W_CHORUS, 0, o);
          return;
        case Button::ChorusI:
        case Button::ChorusII: {
          if (shift) {
            // CHORUS I <-> CHORUS II is a combination press giving I+II (R-U4, v3.2 C-6)
            const int ch = eff(W_CHORUS);
            const bool partnerLit = bt == Button::ChorusI ? (ch == 2 || ch == 3) : (ch == 1 || ch == 3);
            if (partnerLit) {
              if (ch != 3) setField(W_CHORUS, 3, o);  // repeating an active combination does nothing
              return;
            }
          }
          setField(W_CHORUS, bt == Button::ChorusI ? 1 : 2, o);
          return;
        }
        case Button::Portamento:
          setPerf(P_PORTA_ON, st_.perf.v[P_PORTA_ON] ? 0 : 1, o);
          return;
        case Button::Hold:
          setPerf(P_HOLD, st_.perf.v[P_HOLD] ? 0 : 1, o);
          return;
        case Button::ArpOn:
          setPerf(P_ARP_ON, st_.perf.v[P_ARP_ON] ? 0 : 1, o);
          return;
        case Button::Bank: {
          if (idx < 1 || idx > 5) return;
          const int pb = st_.pendingBank;
          auto lit = [&](int b) {
            if (pb == 6) return b == 1 || b == 5;
            if (pb == 7) return b == 2 || b == 5;
            return b == pb;
          };
          int target = idx;
          if (shift) {
            // combination press (R-U4): BANK 1 <-> 5 (bank 6), BANK 2 <-> 5 (bank 7)
            if (idx == 5 && lit(1)) target = 6;
            else if (idx == 5 && lit(2)) target = 7;
            else if (idx == 1 && lit(5)) target = 6;
            else if (idx == 2 && lit(5)) target = 7;
          }
          if (st_.pendingBank != target) {
            st_.pendingBank = target;
            markDirty();
          }
          return;
        }
        case Button::PatchBtn: {
          if (idx < 1 || idx > 8) return;
          const int target = (st_.pendingBank - 1) * 8 + idx;
          if (writeArmed_) doWrite(target);
          else selectSlot(target, o);
          return;
        }
        case Button::Manual: doManual(); return;
        case Button::Write:
          writeArmed_ = !writeArmed_;
          dirty_ = true;
          return;
        case Button::LfoTrig:
          trigPanel_ = true;
          updateLfoTrig();
          return;
      }
      return;
    }
    case CommandType::Release:
      if (static_cast<Button>(c.a) == Button::LfoTrig) {
        trigPanel_ = false;
        updateLfoTrig();
      }
      return;
    case CommandType::Lever: {
      double v = c.f;
      if (v > 1.0) v = 1.0;
      if (v < -1.0) v = -1.0;
      if (panel) {
        cancelArming();
        leverDragging_ = (c.flags & 1) != 0;
      }
      if (v != lever_) {
        lever_ = v;
        engine_.setLever(lever_);
        dirty_ = true;
      }
      return;
    }
    case CommandType::TrigKey:
      trigKey_ = c.b != 0;
      updateLfoTrig();
      return;
    case CommandType::Note:
      if (c.b > 0) noteOnFrom(kSrcKeyboard, c.a, c.b, true);
      else noteOffFrom(kSrcKeyboard, c.a, true);
      return;
    case CommandType::Pedal: {
      const bool down = c.b != 0;
      if (down != pedalKey_) {
        pedalKey_ = down;
        updatePedal();
      }
      return;
    }
    case CommandType::MidiIn: {
      const int port = c.port < kMaxPorts ? c.port : kMaxPorts - 1;
      const int len = c.len <= 24 ? c.len : 24;
      parsers_[port].feed(c.data, len, [&](const uint8_t* m, int n) { handleMidi(m, n, port); });
      return;
    }
    case CommandType::SelectSlot:
      if (c.i >= 1 && c.i <= kNumSlots) {
        if (c.src == Source::Host && c.i == st_.currentSlot) return;  // host restore keeps an EDITED buffer
        selectSlot(c.i, c.src == Source::Host ? Origin::HostProgram : o);
      }
      return;
    case CommandType::Rename: {
      if (c.i < 1 || c.i > kNumSlots) return;
      if (protect()) {
        showMessage(LedMessage::Protected);
        notice(NoticeKind::Protected);
        return;
      }
      Name n;
      int len = 0;
      for (int i = 0; i < c.len && i < 24 && len < kNameMax; ++i) {
        const uint8_t ch = c.data[i];
        n.s[len++] = (ch >= 0x20 && ch <= 0x7E) ? static_cast<char>(ch) : '?';
      }
      while (len > 0 && n.s[len - 1] == ' ') --len;
      n.s[len] = 0;
      if (st_.bank[c.i - 1].name != n) {
        st_.bank[c.i - 1].name = n;
        slotChanged(c.i);
        if (c.i == st_.currentSlot) setEditName(n);
        markDirty();
      }
      return;
    }
    case CommandType::CopySlot: {
      const int from = c.i, to = c.b2 + 1;
      if (from < 1 || from > kNumSlots || to < 1 || to > kNumSlots) return;
      if (protect()) {
        showMessage(LedMessage::Protected);
        notice(NoticeKind::Protected);
        return;
      }
      st_.bank[to - 1] = st_.bank[from - 1];
      slotChanged(to);
      markDirty();
      return;
    }
    case CommandType::SlotToEdit: {
      if (c.i < 1 || c.i > kNumSlots) return;
      const Slot s = st_.bank[c.i - 1];
      setEditPatch(s.patch, o);
      setEditName(s.name);
      st_.manual = true;
      st_.edited = false;
      markDirty();
      return;
    }
    case CommandType::LoadBulk:
    case CommandType::LoadState: {
      Bulk* b = bulk(c.i);
      if (!b) return;
      applyBulk(*b);
      b->busy.store(0, std::memory_order_release);
      return;
    }
    case CommandType::ShowMessage:
      showMessage(static_cast<LedMessage>(c.a));
      return;
    case CommandType::ReleaseAll:
      releaseKeyboard();
      return;
    case CommandType::MidiPortGone:
      // acts as CC123 for the notes of every channel of that input; clears the HOLD set and arpeggio
      for (uint32_t ch = 0; ch < 16; ++ch) engine_.releaseSource(1u + static_cast<uint32_t>(c.port) * 16u + ch);
      return;
    case CommandType::Gesture:
    case CommandType::None:
      return;
  }
}

// ------------------------------------------------------------------------------------------------
// state changes

void Core::emit(const Event& e) {
  if (!evQ_.push(e)) ++dropped_;
}

void Core::notice(NoticeKind k, int i, int j) {
  Event e;
  e.type = EventType::Notice;
  e.a = static_cast<uint8_t>(k);
  e.i = i;
  e.j = j;
  emit(e);
}

void Core::showMessage(LedMessage m) {
  msg_ = m;
  msgEnd_ = engine_.now() + static_cast<int64_t>(2.0 * fs_);
  dirty_ = true;
}

void Core::slotChanged(int slot) {
  Event e;
  e.type = EventType::SlotChanged;
  e.i = slot;
  emit(e);
  ++bankVersion_;
  dirty_ = true;
}

bool Core::setField(int f, int v, Origin o) {
  v = clampi(v, 0, 127);
  if (st_.edit.v[f] == v) return false;  // a write of an unchanged value is not a change
  st_.edit.v[f] = static_cast<uint8_t>(v);
  st_.edited = true;
  Event e;
  e.type = EventType::FieldChanged;
  e.a = static_cast<uint8_t>(f);
  e.i = v;
  e.b = static_cast<uint8_t>(o);
  emit(e);
  markDirty();
  return true;
}

void Core::setEditPatch(const Patch& p, Origin o) {
  for (int f = 0; f < kNumFields; ++f) {
    if (st_.edit.v[f] == p.v[f]) continue;
    st_.edit.v[f] = p.v[f];
    Event e;
    e.type = EventType::FieldChanged;
    e.a = static_cast<uint8_t>(f);
    e.i = p.v[f];
    e.b = static_cast<uint8_t>(o);
    emit(e);
  }
  markDirty();
}

void Core::setEditName(const Name& n) {
  if (st_.editName != n) {
    st_.editName = n;
    markDirty();
  }
}

bool Core::setPerf(int p, int v, Origin o) {
  int lo, hi;
  perfRange(p, lo, hi);
  v = clampi(v, lo, hi);
  const int old = st_.perf.v[p];
  if (old == v) return false;
  st_.perf.v[p] = static_cast<int16_t>(v);
  Event e;
  e.type = EventType::PerfChanged;
  e.a = static_cast<uint8_t>(p);
  e.i = v;
  e.b = static_cast<uint8_t>(o);
  emit(e);
  markDirty();
  switch (p) {
    case P_HOLD: engine_.holdChanged(v != 0); break;
    case P_ARP_ON: engine_.arpChanged(v != 0); break;
    case P_MIDI_CHANNEL:
    case P_OMNI:
      // acts as CC123 for the notes of the affected sources; clears the HOLD set and arpeggio
      engine_.releaseSource(Engine::kAllMidi);
      pedalMidi_ = false;
      trigMidi_ = false;
      updatePedal();
      updateLfoTrig();
      break;
    default: break;
  }
  return true;
}

bool Core::setSetting(int s, int v, Origin o) {
  int lo, hi;
  settingRange(s, lo, hi);
  v = clampi(v, lo, hi);
  if (s == S_OVERSAMPLE) v = v >= 3 ? 4 : 2;
  if (s == S_VARIATION) v = (v + 5) / 10 * 10;
  if (s == S_ZOOM) v = v < 50 ? 0 : (v + 5) / 10 * 10;
  const int old = st_.settings.v[s];
  if (old == v) return false;
  st_.settings.v[s] = static_cast<int16_t>(v);
  if (s == S_OVERSAMPLE) {
    engine_.setOversample(v);
    engine_.holdChanged(st_.perf.v[P_HOLD] != 0);
    latency_.store(engine_.latencySamples(), std::memory_order_relaxed);
    Event e;
    e.type = EventType::Latency;
    e.i = engine_.latencySamples();
    emit(e);
  }
  Event e;
  e.type = EventType::SettingChanged;
  e.a = static_cast<uint8_t>(s);
  e.i = v;
  e.b = static_cast<uint8_t>(o);
  emit(e);
  markDirty();
  return true;
}

void Core::recomputePendingBank() {
  const int b = bankOf(st_.currentSlot);
  st_.pendingBank = b == 0 ? 1 : b;
  dirty_ = true;
}

void Core::selectSlot(int slot, Origin o) {
  const Slot s = st_.bank[slot - 1];
  setEditPatch(s.patch, o);
  setEditName(s.name);
  st_.stored = s.patch;
  st_.edited = false;
  st_.manual = false;
  st_.currentSlot = slot;
  recomputePendingBank();
  Event e;
  e.type = EventType::ProgramChanged;
  e.i = slot;
  emit(e);
  markDirty();
}

void Core::doWrite(int target) {
  writeArmed_ = false;
  dirty_ = true;
  if (protect()) {
    showMessage(LedMessage::Protected);
    return;
  }
  st_.bank[target - 1].patch = st_.edit;
  st_.bank[target - 1].name = st_.editName;
  st_.stored = st_.edit;
  st_.currentSlot = target;
  st_.edited = false;
  st_.manual = false;
  recomputePendingBank();
  slotChanged(target);
  Event e;
  e.type = EventType::ProgramChanged;
  e.i = target;
  emit(e);
  showMessage(LedMessage::WriteOk);
  markDirty();
}

void Core::doManual() {
  st_.manual = true;
  st_.edited = false;
  markDirty();
}

void Core::resetToFirstRun(bool withMessage) {
  CoreState fresh;
  firstRunState(fresh, kbdPlayDefault_);
  const int oldOs = st_.settings.v[S_OVERSAMPLE];
  for (int i = 0; i < kNumSlots; ++i) st_.bank[i] = fresh.bank[i];
  setEditPatch(fresh.edit, Origin::Load);
  st_.editName = fresh.editName;
  st_.stored = fresh.stored;
  st_.edited = fresh.edited;
  st_.manual = fresh.manual;
  st_.currentSlot = fresh.currentSlot;
  st_.pendingBank = fresh.pendingBank;
  for (int p = 0; p < P_COUNT; ++p) setPerf(p, fresh.perf.v[p], Origin::Load);
  for (int s = 0; s < S_COUNT; ++s)
    if (s != S_OVERSAMPLE) setSetting(s, fresh.settings.v[s], Origin::Load);
  if (fresh.settings.v[S_OVERSAMPLE] != oldOs) setSetting(S_OVERSAMPLE, fresh.settings.v[S_OVERSAMPLE], Origin::Load);
  ++bankVersion_;
  Event e;
  e.type = EventType::BankChanged;
  emit(e);
  e.type = EventType::ProgramChanged;
  e.i = st_.currentSlot;
  emit(e);
  if (withMessage) showMessage(LedMessage::Reset);
  markDirty();
}

void Core::applyBulk(Bulk& b) {
  switch (b.kind) {
    case BulkKind::PatchToEdit: {
      setEditPatch(b.patch, Origin::Load);
      setEditName(b.name);
      st_.manual = true;
      st_.edited = false;
      notice(NoticeKind::Loaded);
      break;
    }
    case BulkKind::Bank: {
      if (protect()) {
        showMessage(LedMessage::Protected);
        notice(NoticeKind::Protected);
        return;
      }
      for (int i = 0; i < kNumSlots; ++i) st_.bank[i] = b.bank[i];
      ++bankVersion_;
      Event e;
      e.type = EventType::BankChanged;
      emit(e);
      notice(NoticeKind::BankLoaded);
      markDirty();
      break;
    }
    case BulkKind::SyxImport: {
      if (protect()) {
        showMessage(LedMessage::Protected);
        notice(NoticeKind::Protected);
        return;  // nothing written, 32 messages not applied
      }
      bool written[kNumSlots] = {};
      int nWritten = 0, nDropped = 0;
      const Patch init = initPatch();
      const Name initName = makeName("INIT");
      for (const SyxRecord& r : b.msgs) {
        int slot = -1;
        if (r.bytes[2] == 0x30 && !written[r.bytes[4]]) {
          slot = r.bytes[4] + 1;
        } else {
          for (int s = 0; s < kNumSlots; ++s) {
            if (!written[s] && st_.bank[s].patch == init && st_.bank[s].name == initName) {
              slot = s + 1;
              break;
            }
          }
        }
        if (slot < 0) {
          ++nDropped;
          continue;
        }
        Patch p = initPatch();
        sysex::applyDump(p, r.bytes);
        Slot& dst = st_.bank[slot - 1];
        dst.patch = p;
        // name by source in 106 notation (§4.3)
        char nm[16];
        if (r.bytes[2] == 0x30) {
          const int pp = r.bytes[4];
          nm[0] = pp < 64 ? 'A' : 'B';
          nm[1] = static_cast<char>('1' + (pp % 64) / 8);
          nm[2] = static_cast<char>('1' + pp % 8);
          nm[3] = 0;
        } else {
          const int index = static_cast<int>(&r - b.msgs.data()) + 1;
          std::memcpy(nm, "MANUAL ", 7);
          int len = 7;
          char digits[12];
          int nd = 0;
          int x = index;
          do {
            digits[nd++] = static_cast<char>('0' + x % 10);
            x /= 10;
          } while (x > 0);
          while (nd > 0 && len < kNameMax) nm[len++] = digits[--nd];
          nm[len] = 0;
        }
        dst.name = makeName(nm);
        written[slot - 1] = true;
        ++nWritten;
      }
      ++bankVersion_;
      Event e;
      e.type = EventType::BankChanged;
      emit(e);
      notice(NoticeKind::Imported, nWritten, nDropped);
      markDirty();
      break;
    }
    case BulkKind::State: {
      const auto res = static_cast<BlobResult>(b.stateResult);
      if (res == BlobResult::Empty || res == BlobResult::Invalid) {
        resetToFirstRun(res == BlobResult::Invalid);
        return;
      }
      const CoreState& s = b.state;
      for (int i = 0; i < kNumSlots; ++i) st_.bank[i] = s.bank[i];
      setEditPatch(s.edit, Origin::Load);
      st_.editName = s.editName;
      st_.stored = s.stored;
      st_.edited = s.edited;
      st_.manual = s.manual;
      st_.currentSlot = s.currentSlot;
      st_.pendingBank = s.pendingBank;
      for (int p = 0; p < P_COUNT; ++p) setPerf(p, s.perf.v[p], Origin::Load);
      if (res == BlobResult::Ok)
        for (int k = 0; k < S_COUNT; ++k) setSetting(k, s.settings.v[k], Origin::Load);
      engine_.holdChanged(st_.perf.v[P_HOLD] != 0);
      ++bankVersion_;
      Event e;
      e.type = EventType::BankChanged;
      emit(e);
      e.type = EventType::ProgramChanged;
      e.i = st_.currentSlot;
      emit(e);
      markDirty();
      return;
    }
    default: return;
  }
  // F0 41 32 messages of an accepted file, in file order, as external changes
  for (const ParamRecord& pr : b.params) applyParamMessage(pr.pp, pr.vv, Origin::Load);
}

void Core::applyParamMessage(int pp, int vv, Origin o) {
  if (pp < kNumSliders) {
    setField(pp, vv, o);
  } else if (pp == 0x10) {
    Patch p = st_.edit;
    sysex::applySw1(p, static_cast<uint8_t>(vv));
    const int fs[4] = {W_RANGE, W_PULSE, W_SAW, W_CHORUS};
    for (int f : fs) setField(f, p.v[f], o);
  } else if (pp == 0x11) {
    Patch p = st_.edit;
    sysex::applySw2(p, static_cast<uint8_t>(vv));
    const int fs[4] = {W_PWM_SRC, W_VCF_POL, W_VCA_MODE, W_HPF};
    for (int f : fs) setField(f, p.v[f], o);
  }
}

// ------------------------------------------------------------------------------------------------
// MIDI receive (R-M1, F-11)

void Core::handleMidi(const uint8_t* m, int len, int port) {
  if (len <= 0) return;
  const uint8_t s = m[0];
  if (s >= 0xF8) {
    if (s == 0xF8) engine_.clockTick();
    else if (s == 0xFA) engine_.clockStart();
    return;
  }
  if (s == 0xF0) {
    handleSysex(m, len);
    return;
  }
  if (s >= 0x80 && s < 0xF0) handleChannelMessage(m, len, port);
}

void Core::handleChannelMessage(const uint8_t* m, int len, int port) {
  const int ch = m[0] & 0x0F;
  const int type = m[0] & 0xF0;
  if (!st_.perf.v[P_OMNI] && ch + 1 != st_.perf.v[P_MIDI_CHANNEL]) return;
  const uint32_t source = 1u + static_cast<uint32_t>(port) * 16u + static_cast<uint32_t>(ch);
  switch (type) {
    case 0x90:
      if (len < 3) return;
      if (m[2] == 0) noteOffFrom(source, m[1], false);
      else noteOnFrom(source, m[1], m[2], false);
      return;
    case 0x80:
      if (len < 3) return;
      noteOffFrom(source, m[1], false);
      return;
    case 0xB0: {
      if (len < 3) return;
      handleCC(m[1], m[2]);
      return;
    }
    case 0xE0: {
      if (len < 3) return;
      if (leverDragging_) return;  // incoming pitch bend ignored while the mouse drags the lever
      const int v = m[1] | (m[2] << 7);
      double l = (v - 8192) / 8191.0;
      if (l > 1.0) l = 1.0;
      if (l < -1.0) l = -1.0;
      if (l != lever_) {
        lever_ = l;
        engine_.setLever(l);
        dirty_ = true;
      }
      return;
    }
    case 0xC0:
      if (len < 2) return;
      selectSlot(m[1] + 1, Origin::Midi);
      return;
    default: return;
  }
}

void Core::handleCC(int cc, int v) {
  const Origin o = Origin::Midi;
  auto fld = [&](int f, int val) { setField(f, val, o); };
  switch (cc) {
    case 1:
      trigMidi_ = v >= 64;
      updateLfoTrig();
      return;
    case 3: fld(B_LFO_RATE, v); return;
    case 9: fld(B_LFO_DELAY, v); return;
    case 12: fld(W_RANGE, three(v)); return;
    case 13: fld(B_DCO_LFO, v); return;
    case 14: fld(B_DCO_PWM, v); return;
    case 15: fld(W_PWM_SRC, three(v)); return;
    case 16: fld(W_PULSE, v >= 64 ? 1 : 0); return;
    case 17: fld(W_SAW, v >= 64 ? 1 : 0); return;
    case 28: fld(W_SUB, v >= 64 ? 1 : 0); return;
    case 18: fld(B_SUB_LEVEL, v); return;
    case 19: fld(B_NOISE, v); return;
    case 20: fld(W_HPF, v / 32); return;
    case 21: fld(W_VCF_POL, v >= 64 ? 1 : 0); return;
    case 25: fld(W_VCA_MODE, v >= 64 ? 1 : 0); return;
    case 22: fld(B_VCF_ENV, v); return;
    case 23: fld(B_VCF_LFO, v); return;
    case 24: fld(B_VCF_KYBD, v); return;
    case 74: fld(B_VCF_FREQ, v); return;
    case 71: fld(B_VCF_RES, v); return;
    case 26: fld(B_VCA_LEVEL, v); return;
    case 73: fld(B_ENV_A, v); return;
    case 75: fld(B_ENV_D, v); return;
    case 27: fld(B_ENV_S, v); return;
    case 72: fld(B_ENV_R, v); return;
    case 93: fld(W_CHORUS, v / 32); return;
    case 30:
      setPerf(P_LFO_TRIG_MODE, v >= 64 ? 1 : 0, o);
      return;
    case 87: setPerf(P_BEND_DCO, v, o); return;
    case 5:
      setPerf(P_PORTA_TIME, v, o);
      return;
    case 65:
      setPerf(P_PORTA_ON, v >= 64 ? 1 : 0, o);
      return;
    case 64:
      pedalMidi_ = v >= 64;
      updatePedal();
      return;
    case 7: setPerf(P_VOLUME, v, o); return;
    case 120:
    case 123:
      engine_.allNotes(cc == 120);
      pedalMidi_ = pedalKey_ = false;
      return;
    default: return;  // unlisted CCs are ignored
  }
}

void Core::handleSysex(const uint8_t* m, int len) {
  if (sysex::isDump(m, len)) {
    Patch p = st_.edit;
    sysex::applyDump(p, m);
    setEditPatch(p, Origin::Sysex);
    st_.manual = true;
    st_.edited = false;
    showMessage(LedMessage::Received);
    markDirty();
    return;
  }
  if (sysex::isParam(m, len)) {
    const int pp = m[4];
    if (pp <= 0x11) applyParamMessage(pp, m[5], Origin::Sysex);
  }
}

// ------------------------------------------------------------------------------------------------
// notes and performance sources

void Core::noteOnFrom(uint32_t source, int note, int vel, bool fromKeyboard) {
  if (note < k::kNoteLow || note > k::kNoteHigh) return;  // ignored, including the note-off
  if (fromKeyboard) kbdNotes_[note] = true;
  engine_.noteOn(Engine::makeKey(source, note), note, vel);
}

void Core::noteOffFrom(uint32_t source, int note, bool fromKeyboard) {
  if (note < k::kNoteLow || note > k::kNoteHigh) return;
  if (fromKeyboard) {
    if (!kbdNotes_[note]) return;
    kbdNotes_[note] = false;
  }
  engine_.noteOff(Engine::makeKey(source, note), note);
}

void Core::updatePedal() { engine_.pedal(pedalMidi_ || pedalKey_); }

void Core::updateLfoTrig() {
  engine_.setLfoTrig(trigPanel_ || trigKey_ || trigMidi_);
  dirty_ = true;
}

void Core::releaseKeyboard() {
  for (int n = 0; n < 128; ++n)
    if (kbdNotes_[n]) noteOffFrom(kSrcKeyboard, n, true);
  if (pedalKey_) {
    Command c;
    c.type = CommandType::Pedal;
    c.src = Source::Keyboard;
    c.b = 0;
    handleCommand(c);
  }
  trigPanel_ = trigKey_ = false;
  updateLfoTrig();
  leverDragging_ = false;
  if (lever_ != 0.0) {
    Command c;
    c.type = CommandType::Lever;
    c.src = Source::Keyboard;
    c.f = 0.0f;
    handleCommand(c);
  }
}

// ------------------------------------------------------------------------------------------------
// display

LedState Core::led() const {
  LedState L;
  if (msg_ != LedMessage::None) {
    static const char* texts[] = {"  ", "Pr", "Er", "rc", "ok", "rE"};
    const char* t = texts[static_cast<int>(msg_)];
    L.text[0] = t[0];
    L.text[1] = t[1];
    L.dp = false;
    L.blink = false;
    L.message = msg_;
    return L;
  }
  L.dp = st_.edited;
  L.blink = writeArmed_;
  if (st_.manual) {
    L.text[0] = '-';
    L.text[1] = '-';
  } else {
    const int b = bankOf(st_.currentSlot);
    if (b == 0) {
      L.text[0] = ' ';
      L.text[1] = ' ';
    } else {
      L.text[0] = static_cast<char>('0' + b);
      L.text[1] = static_cast<char>('0' + patchOf(st_.currentSlot));
    }
  }
  return L;
}

uint64_t Core::buttonLeds(uint64_t* blink) const {
  uint64_t on = 0, bl = 0;
  auto set = [&](int bit) { on |= (1ull << bit); };
  const Patch& e = st_.edit;
  auto eff = [&](int f) { return sysex::eff(e, f); };
  if (eff(W_PULSE)) set(L_PULSE);
  if (eff(W_SAW)) set(L_SAW);
  if (st_.perf.v[P_PORTA_ON]) set(L_PORTA);
  const int ch = eff(W_CHORUS);
  if (eff(W_SUB)) set(L_SUB);
  if (ch == 1 || ch == 3) set(L_CHORUS_I);
  if (ch == 2 || ch == 3) set(L_CHORUS_II);
  if (st_.perf.v[P_HOLD]) set(L_HOLD);
  if (st_.perf.v[P_ARP_ON]) set(L_ARP);
  const int pb = st_.pendingBank;
  if (pb == 6) {
    set(L_BANK1);
    set(L_BANK5);
  } else if (pb == 7) {
    set(L_BANK1 + 1);
    set(L_BANK5);
  } else {
    set(L_BANK1 + pb - 1);
  }
  if (trigPanel_ || trigKey_ || trigMidi_) set(L_LFO_TRIG);
  const int cb = bankOf(st_.currentSlot);
  const bool sameBank = cb != 0 && cb == st_.pendingBank;
  if (!st_.manual && sameBank) set(L_PATCH1 + patchOf(st_.currentSlot) - 1);
  if (st_.manual) set(L_MANUAL);
  if (writeArmed_) bl |= 1ull << L_WRITE;
  if (blink) *blink = bl;
  return on;
}

void Core::fillSnapshot(Snapshot& s) const {
  s.seq = snapSeq_;
  s.edit = st_.edit;
  s.editName = st_.editName;
  s.stored = st_.stored;
  s.edited = st_.edited;
  s.manual = st_.manual;
  s.currentSlot = static_cast<int16_t>(st_.currentSlot);
  s.pendingBank = static_cast<int8_t>(st_.pendingBank);
  s.perf = st_.perf;
  s.settings = st_.settings;
  s.led = led();
  s.buttonLeds = buttonLeds(&s.buttonBlink);
  s.writeArmed = writeArmed_;
  s.lfoTrigHeld = trigPanel_ || trigKey_ || trigMidi_;
  s.lever = static_cast<float>(lever_);
  s.latency = engine_.latencySamples();
  s.droppedEvents = dropped_;
  for (int i = 0; i < kNumSlots; ++i) s.bank[i] = st_.bank[i];
  s.bankVersion = bankVersion_;
}

void Core::publishSnapshot() {
  ++snapSeq_;
  fillSnapshot(snap_.back());
  snap_.publish();
  dirty_ = false;
}

}  // namespace vjn6
