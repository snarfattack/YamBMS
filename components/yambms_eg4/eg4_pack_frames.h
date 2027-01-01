// EG4 per-pack CAN frames (0x400-0x4CB): the answer to the inverter's all-zero 0x405.
// Plain C++ with no ESPHome code in it, so bench-test/pack_frames_test.cpp can check it on a PC.
//
// Layout and frame order come from captures of a Z02T05 master with 12 packs (see HANDOFF.md).
// Differences from Z02T05, on purpose:
//   * 0x480 carries real sensor and cell numbers. Z02T05 sends counts.
//   * A pack that is offline, or has no valid data, gets no frames at all.
// NOT VERIFIED: the alarm bits in 0x400 bytes 0-3. Every captured frame had zeros there, so the
// layout of 0x359 bytes 0-3 is assumed.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace yambms_eg4 {

static const size_t MAX_PACKS = 16;  // the pack index is the low 4 bits of the CAN ID

struct Frame {
  uint16_t id;
  uint8_t data[8];
};

struct Pack {
  bool online{false};
  bool charge_allowed{false};
  bool discharge_allowed{false};
  float voltage{NAN};              // V
  float current{NAN};              // A, + = charging
  float soc{NAN};                  // %
  float soh{NAN};                  // %
  float cycles{NAN};
  float capacity{NAN};             // Ah, design capacity of this pack
  float max_charge_current{NAN};   // A, as reported by the pack (register 0x16)
  float max_discharge_current{NAN};// A, as reported by the pack (register 0x27)
  float temperature[4]{NAN, NAN, NAN, NAN};  // degC
  float cell_max{NAN};             // V
  float cell_min{NAN};             // V
  float cell_max_number{NAN};      // 1-16
  float cell_min_number{NAN};      // 1-16
  float protection{NAN};           // register 0x1B
  float warnings{NAN};             // register 0x1A
  std::string firmware;            // as the pack reports it, e.g. "Z02T06"
};

struct Bank {
  float charge_voltage{NAN};       // V, what YamBMS requests
  float discharge_voltage{NAN};    // V
  uint8_t packs_online{0};
  bool shutdown{false};            // 0x300 latched: withdraw both permits
};

inline void put_u16(uint8_t *p, uint16_t v) {
  p[0] = v & 0xFF;
  p[1] = v >> 8;
}

inline uint16_t scale_u16(float v, float k) {
  const long r = std::isnan(v) ? 0 : lroundf(v * k);
  return r < 0 ? 0 : r > 0xFFFF ? 0xFFFF : (uint16_t) r;
}

inline uint16_t scale_s16(float v, float k) {
  long r = std::isnan(v) ? 0 : lroundf(v * k);
  if (r < -32768) r = -32768;
  if (r > 32767) r = 32767;
  return (uint16_t) (int16_t) r;
}

// EG4 register 0x1A / 0x1B bits -> the bits 0x359 uses. Bit 0x1000 is left out: the component calls
// it "Low Capacity", but it is held while a FULL pack has stopped charging.
inline uint16_t alarm_bits(float reg) {
  const uint16_t r = scale_u16(reg, 1.0f);
  uint16_t out = 0;
  if (r & (0x0001 | 0x0002)) out |= 0x0002;  // pack / cell over voltage
  if (r & (0x0004 | 0x0008)) out |= 0x0004;  // pack / cell under voltage
  if (r & (0x0100 | 0x0200)) out |= 0x0008;  // over temperature
  if (r & (0x0400 | 0x0800)) out |= 0x0010;  // under temperature
  if (r & 0x0020) out |= 0x0080;             // discharge over current
  if (r & 0x0010) out |= 0x0100;             // charge over current
  return out;
}

// "Z02T06" -> 2, 6: the last two numbers in the text. Left alone if it has fewer, or they don't fit.
inline void parse_version(const std::string &text, uint8_t &major, uint8_t &minor) {
  unsigned found[2] = {0, 0};
  int n = 0;
  for (size_t i = 0; i < text.size();) {
    if (text[i] < '0' || text[i] > '9') {
      i++;
      continue;
    }
    unsigned v = 0;
    for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; i++)
      if (v <= 255) v = v * 10 + (text[i] - '0');
    found[0] = found[1];
    found[1] = v;
    n++;
  }
  if (n < 2 || found[0] > 255 || found[1] > 255 || (found[0] == 0 && found[1] == 0)) return;
  major = found[0];
  minor = found[1];
}

// Everything the inverter would act on must be present.
inline bool usable(const Pack &p) {
  return p.online && !std::isnan(p.voltage) && !std::isnan(p.current) && !std::isnan(p.soc) &&
         !std::isnan(p.soh) && !std::isnan(p.capacity) && !std::isnan(p.max_charge_current) &&
         !std::isnan(p.max_discharge_current) && !std::isnan(p.cell_max) && !std::isnan(p.cell_min) &&
         !std::isnan(p.temperature[0]);
}

// Order as captured: 0x400 for every pack, then 0x420 for every pack, ... up to 0x4C0.
inline std::vector<Frame> build_answer(const Pack *packs, size_t n, const Bank &bank) {
  static const uint16_t GROUPS[] = {0x400, 0x420, 0x440, 0x460, 0x480, 0x4A0, 0x4C0};
  std::vector<Frame> out;
  if (n > MAX_PACKS) n = MAX_PACKS;
  if (std::isnan(bank.charge_voltage) || std::isnan(bank.discharge_voltage)) return out;
  out.reserve(n * 7);
  for (uint16_t group : GROUPS) {
    for (size_t i = 0; i < n; i++) {
      const Pack &p = packs[i];
      if (!usable(p)) continue;
      Frame f{};
      f.id = group + i;
      uint8_t *d = f.data;

      // hottest and coldest cell sensor, 1-based
      uint8_t hot = 0, cold = 0;
      for (uint8_t k = 1; k < 4; k++) {
        if (std::isnan(p.temperature[k])) continue;
        if (p.temperature[k] > p.temperature[hot]) hot = k;
        if (p.temperature[k] < p.temperature[cold]) cold = k;
      }

      switch (group) {
        case 0x400:
          put_u16(d, alarm_bits(p.protection));
          put_u16(d + 2, alarm_bits(p.warnings));
          d[4] = bank.packs_online;
          d[5] = (uint8_t) scale_u16(p.capacity, 1.0f);
          d[6] = 0;
          if (!bank.shutdown) d[7] = (p.charge_allowed ? 0x80 : 0) | (p.discharge_allowed ? 0x40 : 0);
          break;
        case 0x420:
          put_u16(d, scale_u16(bank.charge_voltage, 10.0f));
          put_u16(d + 2, scale_u16(p.max_charge_current, 10.0f));
          put_u16(d + 4, scale_u16(p.max_discharge_current, 10.0f));
          put_u16(d + 6, scale_u16(bank.discharge_voltage, 10.0f));
          break;
        case 0x440:
          put_u16(d, scale_u16(p.voltage, 100.0f));
          put_u16(d + 2, scale_s16(p.current, 10.0f));
          d[4] = (uint8_t) scale_u16(p.soc, 1.0f);
          d[5] = (uint8_t) scale_u16(p.soh, 1.0f);
          put_u16(d + 6, scale_u16(p.cycles, 1.0f));
          break;
        case 0x460:
          put_u16(d, scale_s16(p.temperature[hot], 10.0f));
          put_u16(d + 2, scale_s16(p.temperature[cold], 10.0f));
          put_u16(d + 4, scale_u16(p.cell_max, 1000.0f));
          put_u16(d + 6, scale_u16(p.cell_min, 1000.0f));
          break;
        case 0x480:
          d[0] = hot + 1;
          d[1] = cold + 1;
          d[2] = (uint8_t) scale_u16(p.cell_max_number, 1.0f);
          d[3] = (uint8_t) scale_u16(p.cell_min_number, 1.0f);
          d[4] = 0x05;  // 2.05, as sent by the Z02T05 master, until the pack's own version is known
          d[5] = 0x02;
          parse_version(p.firmware, d[5], d[4]);
          break;
        case 0x4A0: {
          static const uint8_t NAME[8] = {'B', 'a', 't', 't', 'e', 'r', 'y', '_'};
          for (int k = 0; k < 8; k++) d[k] = NAME[k];
          break;
        }
        case 0x4C0:  // "ID_01" ...
          d[0] = 'I';
          d[1] = 'D';
          d[2] = '_';
          d[3] = '0' + (i + 1) / 10;
          d[4] = '0' + (i + 1) % 10;
          break;
      }
      out.push_back(f);
    }
  }
  return out;
}

// The answer being sent. Its own buffer: Z02T05 shares one with the status frames and corrupts both.
inline std::vector<Frame> &pending_answer() {
  static std::vector<Frame> frames;
  return frames;
}

// The battery acts on exactly this payload and nothing else.
inline bool is_shutdown(const std::vector<uint8_t> &x) {
  if (x.size() != 8 || x[0] != 0x01) return false;
  for (size_t i = 1; i < 8; i++)
    if (x[i] != 0) return false;
  return true;
}

// A non-zero 0x405 is the sixth pack's 0x400 frame, not a request.
inline bool is_pack_data_request(const std::vector<uint8_t> &x) {
  if (x.size() != 8) return false;
  for (uint8_t b : x)
    if (b != 0) return false;
  return true;
}

}  // namespace yambms_eg4
