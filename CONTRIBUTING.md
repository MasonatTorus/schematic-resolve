# Contributing

Thanks for looking. Issues and pull requests are welcome.

- **Build and test before you send a change**:
  `cmake -S . -B build && cmake --build build -j && ctest --test-dir build --output-on-failure`.
  CI runs the same on macOS and Windows; the After Effects target is not built in CI.
- **Never commit any part of the After Effects SDK** (headers, samples, PiPL
  tools, or code copied from its examples). Its licence forbids redistribution.
  Keep it outside the repository and point `AE_SDK_DIR` at it.
- **Golden images and layouts** (`core/tests/golden/`) change only when the
  look is meant to change. Say why in the pull request and regenerate them with
  the commands in `core/README.md`, not by hand.
- **Symbols** live in `core/data/symbols.srl`. Corrections from people who draw
  P&IDs are especially welcome; cite the convention (ISA-5.1, ISO 10628-2) you
  are following.
- **Parameters** are part of saved After Effects projects: never remove or
  reorder one, and add new ones at the end of their group (`docs/SPEC.md`, Versioning).
- Keep the core free of platform and After Effects headers, and keep its
  arithmetic deterministic (no fast-math, no FMA contraction).
- Only contribute material you have the right to release under `LICENSE`,
  including images.
