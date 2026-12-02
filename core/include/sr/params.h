// Effect parameters in core terms. Units follow the Effect Controls (percent
// values are 0-100, pixel values are layer pixels at 100%); the render applies
// `downsample` to every pixel quantity. Defaults are the spec's defaults.
#pragma once
#include <cstdint>
#include <optional>
#include <string>

namespace sr {

enum class DrawBy { Halftone, SymbolChoice, Contours };
enum class StencilInk { Photo, Flat };
enum class Rotation { Orthogonal, Diagonal45, Free };
enum class LookId { DraftingInk, Blueprint, TorusOrange, Redline, Custom };
enum class Connect { Off, Straight, Elbows, Both };
enum class SignalStyle { Electrical, Pneumatic, Mixed };
enum class Order { SweepLR, SweepRL, TopDown, CentreOut, DarkestFirst, Random };
enum class ResolveMode { CellDissolve, Crossfade, Luma };

struct RGB {
  float r = 0, g = 0, b = 0;
};

struct Look {
  RGB paper;
  RGB ink;
  bool lightInk;  // light ink on dark paper (tone = luminance, ghost screens)
};

// Preset paper/ink colours from the prototype.
Look lookPreset(LookId id);
RGB rgbFromHex(uint32_t hex);

struct Params {
  // Drawing
  DrawBy drawBy = DrawBy::Halftone;
  StencilInk stencilInk = StencilInk::Photo;
  double smallestSymbol = 30;   // %
  double largestSymbol = 125;   // %
  // Grid
  double cellSize = 20;         // px
  Rotation rotation = Rotation::Orthogonal;
  double edgeSensitivity = 30;  // %
  // Symbols
  bool famLines = true, famInstruments = true, famValves = true, famEquipment = true;
  double contrast = 150;        // %
  double blankThreshold = 16;   // %
  std::string tagPrefix;        // up to 4 chars
  // Look
  LookId look = LookId::DraftingInk;
  RGB customPaper = rgbFromHex(0xe9e3d3);
  RGB customInk = rgbFromHex(0x1f1c17);
  double lineWeight = 1.4;      // px
  double sourceGhost = 8;       // %
  double paperTexture = 0;      // %
  // Connections
  Connect connect = Connect::Both;
  double reach = 3;             // cells
  double density = 45;          // %
  double toneMatch = 55;        // %
  double processLineWeight = 1.3;  // px
  SignalStyle signalLines = SignalStyle::Mixed;
  bool flowArrows = true;
  // Build-in
  double buildStart = 0;        // frames from layer in point
  double buildDuration = 54;    // frames
  std::optional<double> buildProgress;  // %, set when keyframed
  Order order = Order::SweepLR;
  double popOvershoot = 60;     // %
  // Resolve
  double resolveStart = 76;
  double resolveDuration = 44;
  std::optional<double> resolveProgress;  // %
  ResolveMode resolveMode = ResolveMode::CellDissolve;
  double overlap = 45;          // %
  uint32_t seed = 1928;
  bool showKey = false;

  // Render context (not an Effect Control): AE downsample factor, 1 = full res.
  double downsample = 1.0;

  Look resolvedLook() const;
  // Pixel quantities at render resolution.
  double cellPx() const { return cellSize * downsample; }
};

// Hash of every parameter the layout depends on (not timing, colours or
// weights that only affect the draw). Used as part of the layout cache key.
uint64_t layoutParamHash(const Params& p);
// Hash of everything the symbol atlas depends on.
uint64_t atlasParamHash(const Params& p);

}  // namespace sr
