#pragma once

#include "gtl/phmap.hpp"
#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/round_cards/hand_range.h"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

using namespace std;

class CardsClusterKeyDirectCache;

/**
 * Precomputed lookup from dealt cards to canonical-form IDs (flop/turn/river).
 *
 * An intermediate key is a fast, order-independent encoding of one concrete deal.
 * The two hand-card indices and the community-card indices for the stage are sorted
 * separately, then packed as base-52 digits into a uint64_t. Sorting removes the
 * irrelevant order within each group, but the card identities, including suits, are
 * unchanged, so an intermediate key is not itself a canonical-form ID.
 *
 * Each stage has a map from these keys to canonical-form IDs. Runtime lookups rebuild
 * the inexpensive key instead of canonicalizing the cards again; the direct cluster
 * cache uses the same keys to look up cluster IDs directly.
 */
class SinglePlayerCanonCache {
public:
    using IdMap = gtl::flat_hash_map<uint64_t, uint64_t>;

    struct StageValues {
        array<uint64_t, N_BETTING_STAGES> stage_values{};
        uint8_t n_observed = 0;
    
        span<const uint64_t> observed() const;
        void add(uint64_t value);
    };

    SinglePlayerCanonCache() = default;
    ~SinglePlayerCanonCache() = default;

    uint64_t getCanonicalId(
        const Hand& hand,
        span<const uint8_t> community_cards
    ) const;

    StageValues getCanonicalIdsObservedStages(
        const Hand& hand,
        span<const uint8_t> community_cards,
        bool skip_preflop = false
    ) const;

    void precompute(
        const vector<HandRange>& player_ranges,
        span<const uint8_t> fixed_community_cards
    );

    static uint64_t getIntermediateKey(
        const Hand& hand,
        span<const uint8_t> community_cards
    );

    static StageValues getIntermKeysObservedStages(
        const Hand& hand,
        span<const uint8_t> community_cards,
        bool skip_preflop = true
    );

    const IdMap& getIdMap(Stage stage) const;

private:
    /** Indices into (a,b,c) sorted ascending by card value; used for order-invariant flop keys. */
    static array<uint8_t, 3> argsort3(uint8_t a, uint8_t b, uint8_t c);

    void insertCanonicalMapping(
        Stage stage,
        uint64_t interm_key,
        uint64_t canonical_id
    );

    IdMap& getMutableIdMap(Stage stage);

    IdMap flop_id_to_canonical_id_map_;
    IdMap turn_id_to_canonical_id_map_;
    IdMap river_id_to_canonical_id_map_;
};
