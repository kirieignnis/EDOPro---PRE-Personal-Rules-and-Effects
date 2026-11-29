#ifndef EFFECT_HINT_H
#define EFFECT_HINT_H

// PRE (Personal Rules and Effects): shows, in the Card Info panel, the part of the
// card text that corresponds to the effect the player is being asked to activate.
// EDOPro stores each card text as a single block, so the right sentence is picked
// with heuristics (effect description index, timing keywords, activation location).

#include <cstdint>
#include <string>
#include <vector>

namespace ygo {
namespace EffectHint {

// Splits a card text into sentences/bullet points.
std::vector<std::wstring> Split(const std::wstring& text);

// Returns the sentence of the card text that best matches the effect.
// desc: effect description sent by the core (0 if unknown)
// location: location the effect is activated from (LOCATION_* value, 0 if unknown)
// event: event text shown by the client (may be empty)
std::wstring Pick(uint32_t code, uint64_t desc, uint32_t location, const std::wstring& event, bool compat);

}
}

#endif
