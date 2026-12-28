#pragma once

#include <cstddef>
#include <optional>

#include "pattern.h"

namespace deep303 {

// Number of built-in classic acid presets (A1 .. A4).
inline constexpr std::size_t kBuiltInPresetCount = 4;

// Display name for built-in preset index 0..3 (A1 Acid House, A2 Chicago
// Squelch, A3 Berlin 303, A4 Hypnotic Arp). Returns nullptr when the index is
// out of range.
const char* builtInPresetName(std::size_t index) noexcept;

// Built-in preset pattern for index 0..3. Returns std::nullopt when the index
// is out of range. Every returned pattern is valid and non-empty.
std::optional<Pattern> builtInPreset(std::size_t index) noexcept;

}  // namespace deep303
