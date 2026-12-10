// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"

namespace mq {

// Parse a cartridge.json buffer into `out`. Returns true if at least 1 valid lesson was parsed.
bool parse_cartridge_json(const char* json, size_t len, Cartridge& out);

// Lightweight header-only scan for multi-cartridge discovery (never touches Cartridge pools).
bool parse_cartridge_header_json(const char* json, size_t len, CartridgeInfo& out);

// Load a built-in fallback starter cartridge (used if no external cartridge.json is loaded).
void load_builtin_cartridge(Cartridge& out);

// Parse and serialize save.json
bool parse_save_json(const char* json, size_t len, SaveData& out);
size_t serialize_save_json(const SaveData& save, char* out, size_t cap);

// Helpers
const char* rank_to_str(Rank r);
Rank str_to_rank(const char* s);

} // namespace mq
