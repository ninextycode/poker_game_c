#pragma once

#include "gtl/phmap.hpp"
#include "gtl/phmap_utils.hpp"
#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "round_view/canonical_form_cards.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

using namespace std;

namespace canonical_map {

constexpr size_t k_max_key_cards = 15;

// Multihand maps only ever cover heads-up.
constexpr size_t k_multihand_players = 2;

enum class MapKind : uint8_t {
    SHSD = 0,
    SHSI = 1,
    MHSD = 2,
    MHSI = 3,
};

struct MapKey {
    uint8_t stage = 0;
    uint8_t n_cards = 0;
    array<uint8_t, k_max_key_cards> cards{};

    friend bool operator==(MapKey a, MapKey b) noexcept {
        if (a.stage != b.stage || a.n_cards != b.n_cards) {
            return false;
        }
        return memcmp(a.cards.data(), b.cards.data(), a.n_cards) == 0;
    }
};

static_assert(is_trivially_copyable_v<MapKey>);

struct MapKeyHash {
    size_t operator()(MapKey k) const noexcept {
        size_t h = gtl::HashState().combine(0, k.stage, k.n_cards);
        for (uint8_t i = 0; i < k.n_cards; ++i) {
            h = gtl::HashState().combine(h, k.cards[i]);
        }
        return h;
    }
};

using CanonMap = gtl::flat_hash_map<MapKey, uint64_t, MapKeyHash>;

namespace detail {

constexpr array<char, 8> k_map_magic{{'C', 'A', 'N', 'M', 'A', 'P', 'v', '4'}};

struct MapFileHeader {
    array<char, 8> magic{};
    uint8_t kind = 0;
    uint8_t n_players = 1;
    array<uint8_t, 6> reserved{};
};

static_assert(is_trivially_copyable_v<MapFileHeader>);

inline CanonicalFormCards::CanonicalFormType formTypeForKind(MapKind kind) {
    switch (kind) {
        case MapKind::SHSD:
        case MapKind::MHSD:
            return CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT;
        case MapKind::SHSI:
        case MapKind::MHSI:
            return CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT;
    }
    throw invalid_argument("canonical_map: invalid MapKind");
}

}  // namespace detail

inline bool isSingleHandKind(MapKind kind) {
    return kind == MapKind::SHSD || kind == MapKind::SHSI;
}

inline string kindLabel(MapKind kind) {
    switch (kind) {
        case MapKind::SHSD: return "shsd";
        case MapKind::SHSI: return "shsi";
        case MapKind::MHSD: return "mhsd";
        case MapKind::MHSI: return "mhsi";
    }
    return "?";
}

inline MapKey makeMapKey(const vector<Hand>& hands, const vector<uint8_t>& community_cards) {
    MapKey key;
    key.stage = static_cast<uint8_t>(stageFromNCommunityCards(community_cards.size()));
    for (const Hand& hand : hands) {
        key.cards[key.n_cards++] = hand[0];
        key.cards[key.n_cards++] = hand[1];
    }
    for (uint8_t card : community_cards) {
        key.cards[key.n_cards++] = card;
    }
    return key;
}

inline uint64_t canonicalValueForDeal(
    MapKind kind,
    const vector<Hand>& hands,
    const vector<uint8_t>& community_cards
) {
    if (isSingleHandKind(kind)) {
        if (hands.size() != 1) {
            throw invalid_argument("canonical_map: single-hand kind requires exactly one hand");
        }
        array<uint8_t, 7> all_cards{};
        const size_t n_cards = 2 + community_cards.size();
        all_cards[0] = hands[0][0];
        all_cards[1] = hands[0][1];
        copy(community_cards.begin(), community_cards.end(), all_cards.begin() + 2);
        return CanonicalFormCards::getCardsFormId(all_cards.data(), n_cards);
    }
    const auto form_type = detail::formTypeForKind(kind);
    return CanonicalFormCards::handsAndBoardToCanonical(hands, community_cards, form_type).form_id;
}

}  // namespace canonical_map
