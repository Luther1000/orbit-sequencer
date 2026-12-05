// Orbit Sequencer - compact binary song (de)serialisation
#pragma once
#include "Model.h"
#include <vector>
#include <cstdint>

namespace orbit
{
std::vector<uint8_t> serializeSong (const Song& song);
bool deserializeSong (const uint8_t* data, size_t size, Song& out);

// Single pattern slot, for copy/paste between slots
std::vector<uint8_t> serializePattern (const PatternSlot& slot);
bool deserializePattern (const uint8_t* data, size_t size, PatternSlot& out);
}
