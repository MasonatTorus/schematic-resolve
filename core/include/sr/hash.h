// Counter-based hashing: every random choice in the effect is a pure function
// of (seed, cell index, purpose), never a running generator, so any frame,
// tile or thread gets the same answer (spec: "Time model and determinism").
//
// The same function is implemented in core/tests/golden/srhash.js for the
// reference engine; the two must stay identical.
#pragma once
#include <cstdint>

namespace sr {

// Purpose tags. Values are part of the file format of every saved project's
// look: never renumber, only append.
enum class Purpose : uint32_t {
  RunnerUp = 1,     // pick the second-best symbol (35%)
  ValveRiser = 2,   // stand a valve vertically on a riser (30%)
  Variant = 3,      // instrument tag variant
  Jitter = 4,       // arrival-order jitter
  LinkRight = 10,   // straight run to the right, density gate
  LinkDown = 11,    // straight run downward, density gate
  ElbowGate = 12,   // elbow link, density gate
  ElbowDx = 13,
  ElbowDySign = 14,
  ElbowDy = 15,
  ElbowBend = 16,   // which corner the elbow turns at
  StyleRight = 20,  // signal style when Signal Lines = Mixed
  StyleDown = 21,
  StyleElbow = 22,
  ArrowRight = 30,  // flow arrow on a process line
  ArrowDown = 31,
  ArrowElbow = 32,
  PaperGrain = 40,  // paper texture (indexed by pixel, not cell)
};

inline uint32_t fmix32(uint32_t h) {
  h ^= h >> 16;
  h *= 0x85EBCA6Bu;
  h ^= h >> 13;
  h *= 0xC2B2AE35u;
  h ^= h >> 16;
  return h;
}

inline uint32_t hash3(uint32_t seed, uint32_t index, uint32_t purpose) {
  uint32_t h = fmix32(seed + 0x9E3779B9u);
  h = fmix32(h + index * 0xCC9E2D51u);
  h = fmix32(h ^ ((purpose + 1u) * 0x1B873593u));
  return h;
}

// Uniform in [0, 1).
inline double hashUnit(uint32_t seed, uint32_t index, Purpose p) {
  return hash3(seed, index, static_cast<uint32_t>(p)) / 4294967296.0;
}

}  // namespace sr
