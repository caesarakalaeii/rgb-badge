// AP33772S source PDO words (SRCPDO 0x20, SRC_*_PDO1-13 0x21-0x2D) and the
// request word (PD_REQMSG 0x31, DS46176 Rev. 10-2 Table 2). The datasheet
// does not print the PDO bit layout; it is the one the CentyLab AP33772S
// library decodes on working hardware. No Arduino dependency: test/test_pd.cpp
// runs on the host.
#pragma once
#include <stdint.h>

struct Pdo {
  bool detected;         // bit 15: the source offers this slot
  bool apdo;             // bit 14: PPS (slots 1-7) or AVS (8-13) instead of fixed
  uint32_t mv;           // bits 7:0, the (maximum) voltage
  uint32_t ma;           // from bits 13:10, the lower end of the current class
  uint8_t current_code;  // bits 13:10 as they are
};

// index is the slot, 1-13. Slots 8-13 are the EPR ones and count in 200 mV.
inline Pdo pdo_decode(int index, uint16_t w) {
  uint8_t code = w >> 10 & 0xF;
  return {(w & 0x8000) != 0, (w & 0x4000) != 0, (w & 0xFF) * (index >= 8 ? 200u : 100u),
          code == 15 ? 5000u : 1000u + 250u * code, code};
}

// The highest voltage the PDB may ask for (docs/pdb-spec.md section 2): the
// VBUS TVS stands off 28 V and the AP33772S's VBUS pins end at 31 V.
const uint32_t PD_MAX_MV = 28000;

inline bool pd_requestable(const Pdo &p) { return p.detected && !p.apdo && p.mv <= PD_MAX_MV; }

// May the 5 V LED buck run? Only on a contract of 9 V or more (the LM5143
// needs 9-28 V on VIN, docs/pdb-spec.md section 6), and only while the rail
// current and the hotter of the two TMP102s stay within the limits given.
// A failed read of the contract arrives as a negative voltage.
const long RAIL_MIN_CONTRACT_MV = 9000;

inline bool rail_ok(long contract_mv, double amps, double celsius, double max_amps, double max_celsius) {
  return contract_mv >= RAIL_MIN_CONTRACT_MV && amps <= max_amps && celsius <= max_celsius;
}

// Request word for a fixed PDO. VOLTAGE_SEL (bits 7:0) has no meaning there.
inline uint16_t pd_request_fixed(int index, uint8_t current_code) {
  return (uint16_t)(index << 12 | (current_code & 0xF) << 8);
}
