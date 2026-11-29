#include "effect_hint.h"
#include <algorithm>
#include <cwctype>
#include "common.h"
#include "data_manager.h"

namespace ygo {
namespace EffectHint {

namespace {

std::wstring Trim(const std::wstring& s) {
	size_t b = 0, e = s.size();
	while(b < e && std::iswspace(s[b])) ++b;
	while(e > b && std::iswspace(s[e - 1])) --e;
	return s.substr(b, e - b);
}

std::wstring Lower(std::wstring s) {
	for(auto& c : s)
		c = static_cast<wchar_t>(std::towlower(c));
	return s;
}

bool StartsWith(const std::wstring& s, const wchar_t* prefix) {
	return s.rfind(prefix, 0) == 0;
}

bool Has(const std::wstring& lower, const wchar_t* word) {
	return lower.find(word) != std::wstring::npos;
}

// Sentences that describe rules or limits rather than an activated effect.
bool IsMeta(const std::wstring& s) {
	return StartsWith(s, L"You can only") || StartsWith(s, L"(This card is") || StartsWith(s, L"Must be")
		|| StartsWith(s, L"Cannot be Normal Summoned");
}

// Activated effects in modern card text always have an activation condition (":")
// and/or a cost (";").
bool IsCandidate(const std::wstring& s) {
	return !IsMeta(s) && (s.find(L':') != std::wstring::npos || s.find(L';') != std::wstring::npos);
}

// Text before the first ':' (the activation condition), lowercased.
std::wstring ConditionPart(const std::wstring& s) {
	auto pos = s.find(L':');
	return Lower(pos == std::wstring::npos ? s : s.substr(0, pos));
}

enum Tag : uint32_t {
	T_NSUM = 1 << 0, T_SPSUM = 1 << 1, T_FLIP = 1 << 2, T_DESTROYED = 1 << 3, T_TOGRAVE = 1 << 4,
	T_STANDBY = 1 << 5, T_END = 1 << 6, T_BATTLE = 1 << 7, T_QUICK = 1 << 8, T_GY = 1 << 9,
	T_HAND = 1 << 10, T_DRAW = 1 << 11, T_BANISHED = 1 << 12
};

uint32_t SegmentTags(const std::wstring& seg) {
	const auto c = ConditionPart(seg);
	const auto all = Lower(seg);
	uint32_t t = 0;
	if(Has(c, L"normal summon")) t |= T_NSUM;
	if(Has(c, L"special summoned")) t |= T_SPSUM;
	if(Has(c, L"flip") ) t |= T_FLIP;
	if(Has(c, L"destroyed")) t |= T_DESTROYED;
	if(Has(c, L"sent to the gy") || Has(c, L"sent to the graveyard")) t |= T_TOGRAVE;
	if(Has(c, L"standby phase")) t |= T_STANDBY;
	if(Has(c, L"end phase")) t |= T_END;
	if(Has(c, L"attack") || Has(c, L"battle") || Has(c, L"damage step") || Has(c, L"damage calculation")) t |= T_BATTLE;
	if(Has(c, L"quick effect") || Has(c, L"either player's turn") || Has(c, L"activates") || Has(c, L"is activated")) t |= T_QUICK;
	if(Has(all, L"in your gy") || Has(all, L"from your gy") || Has(all, L"in your graveyard") || Has(all, L"from your graveyard")
	   || Has(all, L"banish this card from your gy") || Has(all, L"banish this card from your graveyard")) t |= T_GY;
	if(Has(all, L"from your hand") || Has(all, L"discard this card") || Has(all, L"reveal this card")) t |= T_HAND;
	if(Has(c, L"draw")) t |= T_DRAW;
	if(Has(c, L"banished")) t |= T_BANISHED;
	return t;
}

uint32_t EventTags(const std::wstring& event) {
	const auto e = Lower(event);
	uint32_t t = 0;
	if(Has(e, L"normal summon")) t |= T_NSUM;
	if(Has(e, L"special summon")) t |= T_SPSUM;
	if(Has(e, L"flip")) t |= T_FLIP;
	if(Has(e, L"destroyed")) t |= T_DESTROYED;
	if(Has(e, L"graveyard") || Has(e, L"gy")) t |= T_TOGRAVE;
	if(Has(e, L"standby")) t |= T_STANDBY;
	if(Has(e, L"end phase")) t |= T_END;
	if(Has(e, L"attack") || Has(e, L"battle") || Has(e, L"damage")) t |= T_BATTLE;
	if(Has(e, L"activat") || Has(e, L"chain")) t |= T_QUICK;
	if(Has(e, L"draw")) t |= T_DRAW;
	if(Has(e, L"banish")) t |= T_BANISHED;
	return t;
}

int PopCount(uint32_t v) {
	int n = 0;
	for(; v; v &= v - 1) ++n;
	return n;
}

}

std::vector<std::wstring> Split(const std::wstring& text) {
	std::vector<std::wstring> out;
	std::wstring cur;
	bool in_quotes = false;
	auto flush = [&]() {
		auto t = Trim(cur);
		if(!t.empty())
			out.push_back(t);
		cur.clear();
	};
	for(size_t i = 0; i < text.size(); ++i) {
		const wchar_t ch = text[i];
		if(ch == L'\r')
			continue;
		if(ch == L'\n') {
			flush();
			in_quotes = false;
			continue;
		}
		if(ch == L'●' && !Trim(cur).empty()) // bullet point starts a new effect
			flush();
		cur.push_back(ch);
		if(ch == L'"')
			in_quotes = !in_quotes;
		if(!in_quotes && ch == L'.' && i + 2 < text.size() && text[i + 1] == L' ') {
			const wchar_t next = text[i + 2];
			if(std::iswupper(next) || next == L'●' || next == L'(' || next == L'"')
				flush();
		}
	}
	flush();
	return out;
}

std::wstring Pick(uint32_t code, uint64_t desc, uint32_t location, const std::wstring& event, bool compat) {
	if(code == 0)
		return {};
	const auto view = gDataManager->GetText(code);
	const std::wstring text(view.data(), view.size());
	const auto segs = Split(text);
	std::vector<const std::wstring*> cands;
	for(const auto& s : segs)
		if(IsCandidate(s))
			cands.push_back(&s);
	if(cands.empty())
		return {};
	if(cands.size() == 1)
		return *cands[0];
	// Effect description index (aux.Stringid(id, n)) usually follows the text order.
	int index = -1;
	if(desc != 0) {
		uint64_t dcode = compat ? (desc >> 4) : (desc >> 20);
		uint64_t did = compat ? (desc & 0xf) : (desc & 0xfffff);
		if(dcode == code)
			index = static_cast<int>(did);
	}
	uint32_t want = EventTags(event);
	const bool from_gy = location == LOCATION_GRAVE;
	if(from_gy)
		want |= T_GY;
	if(location == LOCATION_HAND)
		want |= T_HAND;
	const std::wstring* best = nullptr;
	int best_score = -1000;
	for(size_t i = 0; i < cands.size(); ++i) {
		const uint32_t tags = SegmentTags(*cands[i]);
		int score = 2 * PopCount(tags & want);
		if((tags & T_GY) && !from_gy)
			score -= 3;
		if(from_gy && !(tags & T_GY))
			score -= 2;
		if(index >= 0 && static_cast<size_t>(index) == i)
			score += 1;
		if(score > best_score) {
			best_score = score;
			best = cands[i];
		}
	}
	return best ? *best : std::wstring{};
}

}
}
