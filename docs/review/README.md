# Symbol review sheet

`symbol-review.pdf` is the sheet a process engineer fills in to sign off the symbol library before release (spec: Risks). It is A4 landscape and prints in black on white.

Regenerate it after any change to `core/data/symbols.srl`, the "Symbol library" table in `docs/SPEC.md` or `questions.json`:

```sh
node docs/review/make_symbol_review.mjs      # needs a C++17 compiler, cmake and Google Chrome
```

- `symbol_review_render.cpp` draws every picture with the real core (library parser, atlas, `drawFrame`, link drawing). It is compiled straight from `core/src` and is not part of the product build.
- `make_symbol_review.mjs` builds and runs it, reads the spec table, writes the sheet as HTML and prints it with headless Chrome.
- `questions.json` holds the questions on the last pages, written by hand from the drawn symbols.
