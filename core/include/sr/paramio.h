// Text parameter files for the command line tool and tests:
//   # comment (a '#' followed by a space, or at the start of a line)
//   key = value
// Keys are the spec's control names in snake case (cell_size, look, ...).
#pragma once
#include <string>

#include "sr/params.h"

namespace sr {

// Apply one key/value. Returns false and sets err for unknown keys or values.
bool setParam(Params& p, const std::string& key, const std::string& value, std::string* err);
bool loadParamFile(const std::string& path, Params& p, std::string* err);
bool parseParamText(const std::string& text, Params& p, std::string* err);
// All keys with their current values, in the spec's order.
std::string dumpParams(const Params& p);

}  // namespace sr
