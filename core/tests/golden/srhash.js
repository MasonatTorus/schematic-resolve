// Counter-based hash shared with core/include/sr/hash.h. Must stay identical.
const srFmix = h => { h ^= h >>> 16; h = Math.imul(h, 0x85EBCA6B); h ^= h >>> 13; h = Math.imul(h, 0xC2B2AE35); h ^= h >>> 16; return h >>> 0; };
function srHash3(seed, idx, purpose) {
  let h = srFmix((seed + 0x9E3779B9) >>> 0);
  h = srFmix((h + Math.imul(idx, 0xCC9E2D51)) >>> 0);
  h = srFmix((h ^ Math.imul(purpose + 1, 0x1B873593)) >>> 0);
  return h >>> 0;
}
// SRH(cell index, purpose) in [0,1) for the current seed.
const SRH = (i, p) => srHash3(V.seed >>> 0, i, p) / 4294967296;
