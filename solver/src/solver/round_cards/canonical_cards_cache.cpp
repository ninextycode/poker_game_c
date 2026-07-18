#include "solver/round_cards/canonical_cards_cache.h"
#include "hand_data/card.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/generate_combinations.h"
#include <cstdint>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <omp.h>

namespace {

string formatCards(const vector<uint8_t>& cards) {
    string s;
    for (size_t i = 0; i < cards.size(); ++i) {
        if (i > 0) {
            s += ' ';
        }
        s += Card::cardIndexToString(cards[i]);
    }
    return s.empty() ? "-" : s;
}

string formatCanonicalConflict(
    Stage stage,
    uint64_t intermediate_key,
    uint64_t existing_canonical_id,
    uint64_t new_canonical_id
) {
    const size_t n_cards = 2 + nCardsOnStage(stage);
    ostringstream oss;
    oss << "SinglePlayerCanonCache: conflicting canonical mapping\n"
        << "  stage=" << to_string(stage) << "\n"
        << "  intermediate_key=" << intermediate_key << "\n"
        << "  new canonical_id=" << new_canonical_id
        << " (" << n_cards << " cards): ["
        << formatCards(CanonicalFormCards::getCardsById(new_canonical_id, n_cards)) << "]\n"
        << "  existing canonical_id=" << existing_canonical_id
        << " (" << n_cards << " cards): ["
        << formatCards(CanonicalFormCards::getCardsById(existing_canonical_id, n_cards)) << "]";
    return oss.str();
}

size_t stageKeyIndex(Stage stage) {
    return static_cast<size_t>(stage) - static_cast<size_t>(Stage::FLOP);
}

// Insert-or-verify into an explicit map. Shared by both the per-thread accumulators
// used during precompute and the final serial merge.
void insertCanonicalMappingInto(
    SinglePlayerCanonCache::IdMap& id_map,
    Stage stage,
    uint64_t intermediate_key,
    uint64_t canonical_id
) {
    auto [existing_it, inserted] = id_map.try_emplace(intermediate_key, canonical_id);
    if (!inserted) {
        uint64_t existing_canonical_id = existing_it->second;
        if (existing_canonical_id != canonical_id) {
            throw runtime_error(formatCanonicalConflict(
                stage,
                intermediate_key,
                existing_canonical_id,
                canonical_id
            ));
        }
    }
}

}  // namespace


span<const uint64_t> SinglePlayerCanonCache::StageValues::observed() const {
    return span<const uint64_t>(stage_values.data(), n_observed);
}

void SinglePlayerCanonCache::StageValues::add(uint64_t value) {
    stage_values[n_observed++] = value;
}


array<uint8_t, 3> SinglePlayerCanonCache::argsort3(uint8_t a, uint8_t b, uint8_t c) {
    if (a <= b && a <= c) {
        if (b <= c) {
            return {0, 1, 2};
        } else {
            return {0, 2, 1};
        }

    } else if (b <= a && b <= c) {
        if (a <= c) {
            return {1, 0, 2};
        } else {
            return {1, 2, 0};
        }

    } else if (a <= b) {
        return {2, 0, 1};

    } else {
        return {2, 1, 0};
    }
}

const SinglePlayerCanonCache::IdMap& SinglePlayerCanonCache::getIdMap(Stage stage) const {
    switch (stage) {
        case Stage::FLOP: return flop_id_to_canonical_id_map_;
        case Stage::TURN: return turn_id_to_canonical_id_map_;
        case Stage::RIVER: return river_id_to_canonical_id_map_;
        default:
            throw invalid_argument("SinglePlayerCanonCache: invalid stage");
    }
}

SinglePlayerCanonCache::IdMap& SinglePlayerCanonCache::getIdMap(Stage stage) {
    switch (stage) {
        case Stage::FLOP: return flop_id_to_canonical_id_map_;
        case Stage::TURN: return turn_id_to_canonical_id_map_;
        case Stage::RIVER: return river_id_to_canonical_id_map_;
        default:
            throw invalid_argument("SinglePlayerCanonCache: invalid stage");
    }
}

void SinglePlayerCanonCache::insertCanonicalMapping(
    Stage stage,
    uint64_t intermediate_key,
    uint64_t canonical_id
) {
    insertCanonicalMappingInto(getIdMap(stage), stage, intermediate_key, canonical_id);
}

void SinglePlayerCanonCache::precompute(
    const vector<HandRange>& player_ranges,
    span<const uint8_t> input_community_cards
) {
    // TODO add "reserve" for map based on practical results

    if (player_ranges.size() == 0) {
        throw invalid_argument("SinglePlayerCanonCache: player_ranges is empty");
    }
    size_t n_fixed_cc = input_community_cards.size();
    if (n_fixed_cc != 0 &&
        n_fixed_cc != 3 &&
        n_fixed_cc != 4 &&
        n_fixed_cc != 5
    ) {
        throw invalid_argument("SinglePlayerCanonCache: wrong fixed_community_cards size");
    }

    array<uint8_t, 5> sorted_flop_community_cards{};
    copy(input_community_cards.begin(), input_community_cards.end(), sorted_flop_community_cards.begin());
    if (n_fixed_cc > 3) {
        std::sort(sorted_flop_community_cards.begin(), sorted_flop_community_cards.begin() + 3);
    }
    span<const uint8_t> community_cards_span(sorted_flop_community_cards.data(), n_fixed_cc);

    array<bool, 1326> common_hands_mask =
        player_ranges[0].getAliveHandsMask(community_cards_span);

    for (size_t i = 1; i < player_ranges.size(); i++) {
        array<bool, 1326> new_alive_hands_mask =
            player_ranges[i].getAliveHandsMask(community_cards_span);
        for (size_t j = 0; j < common_hands_mask.size(); ++j) {
            common_hands_mask[j] |= new_alive_hands_mask[j];
        }
    }
    vector<Hand> hands;
    for (size_t i = 0; i < 1326; i++) {
        if (common_hands_mask[i]) {
            hands.push_back(Hand::from1326Index(i));
        }
    }

    // Preflop canonical ids are computed on the fly; only flop/turn/river are cached.

    // hands + fixed community cards, by stages, starting with 3 for flop.
    // Kept serial: this only iterates over alive hands for the fixed prefix (<= 1326,
    // no board fan-out), so the OpenMP fork/join overhead would not pay off. The
    // expensive combinatorial fan-out is handled by the parallel extra-cards loop below.
    for (size_t n_fixed_cards = 3; n_fixed_cards <= n_fixed_cc; n_fixed_cards++) {
        Stage stage = stageFromNCommunityCards(n_fixed_cards);
        span<const uint8_t> community_cards = community_cards_span.subspan(0, n_fixed_cards);
        vector<uint8_t> all_cards(2 + n_fixed_cards);
        for (size_t i = 0; i < n_fixed_cards; i++) {
            all_cards[i + 2] = sorted_flop_community_cards[i];
        }
        for (const Hand& hand : hands) {
            all_cards[0] = hand[0];
            all_cards[1] = hand[1];

            uint64_t interm_key = getIntermediateKey(hand, community_cards);
            vector<uint8_t> state_indep_canonical_cards =
                CanonicalFormCards::cardsToCanonicalForm(
                    all_cards, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
                );
            uint64_t state_indep_canonical_id =
                CanonicalFormCards::getCardsFormId(state_indep_canonical_cards);
            insertCanonicalMapping(
                stage,
                interm_key,
                state_indep_canonical_id
            );
        }
    }

    // generate combinations of extra community cards, till river
    vector<bool> fixed_community_cards_mask(52, false);
    for (size_t i = 0; i < n_fixed_cc; i++) {
        fixed_community_cards_mask[sorted_flop_community_cards[i]] = true;
    }

    size_t max_extra_cards = 5 - n_fixed_cc;
    size_t n_extra_cards;
    if (n_fixed_cc == 0) {
        n_extra_cards = 3;
    } else {
        n_extra_cards = 1;
    }

    for (; n_extra_cards <= max_extra_cards; n_extra_cards++) {
        vector<vector<uint8_t>> extra_cc_combs;
        generateCombinations(
            extra_cc_combs,
            n_extra_cards,
            fixed_community_cards_mask
        );

        Stage stage = stageFromNCommunityCards(n_fixed_cc + n_extra_cards);

        // Pre-size flat (key, id) buffers and have each thread write to its own
        // disjoint slots (ci * stride + hand_idx). Index assignment is lock-free and
        // thread-safe; the parallel region stays exception-free since all the
        // conflict-checked inserts happen once in the serial build below.
        // Slots for hands that collide with the board keep the k_empty_key sentinel.
        // Real intermediate keys are base-52 encodings of <= 7 cards (< 52^7), so
        // they can never collide with the sentinel.
        constexpr uint64_t k_empty_key = numeric_limits<uint64_t>::max();
        const size_t stride = hands.size();
        const size_t total_slots = extra_cc_combs.size() * stride;
        vector<uint64_t> keys(total_slots, k_empty_key);
        vector<uint64_t> ids(total_slots);

        #pragma omp parallel for schedule(dynamic)
        for (size_t ci = 0; ci < extra_cc_combs.size(); ci++) {
            const vector<uint8_t>& extra_cc = extra_cc_combs[ci];

            vector<uint8_t> community_cards(n_fixed_cc + n_extra_cards);
            vector<uint8_t> all_cards(2 + n_fixed_cc + n_extra_cards);
            for (size_t i = 0; i < n_fixed_cc; i++) {
                all_cards[i + 2] = sorted_flop_community_cards[i];
                community_cards[i] = sorted_flop_community_cards[i];
            }
            for (size_t i = 0; i < n_extra_cards; i++) {
                all_cards[i + 2 + n_fixed_cc] = extra_cc[i];
                community_cards[i + n_fixed_cc] = extra_cc[i];
            }

            const size_t base = ci * stride;
            for (size_t hi = 0; hi < hands.size(); hi++) {
                const Hand& hand = hands[hi];
                if (hand.intersects(extra_cc)) { continue; }

                all_cards[0] = hand[0];
                all_cards[1] = hand[1];

                uint64_t interm_key = getIntermediateKey(hand, community_cards);
                vector<uint8_t> state_indep_canonical_cards =
                    CanonicalFormCards::cardsToCanonicalForm(
                        all_cards, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
                    );
                uint64_t state_indep_canonical_id =
                    CanonicalFormCards::getCardsFormId(
                        state_indep_canonical_cards.data(), state_indep_canonical_cards.size()
                    );

                keys[base + hi] = interm_key;
                ids[base + hi] = state_indep_canonical_id;
            }
        }

        IdMap& dst = getIdMap(stage);
        dst.reserve(dst.size() + total_slots);
        for (size_t i = 0; i < total_slots; i++) {
            if (keys[i] == k_empty_key) { continue; }
            insertCanonicalMappingInto(dst, stage, keys[i], ids[i]);
        }
    }
}

uint64_t SinglePlayerCanonCache::getCanonicalId(
    const Hand& hand, span<const uint8_t> community_cards
) const {
    Stage stage = stageFromNCommunityCards(community_cards.size());

    if (stage == Stage::PREFLOP) {
        return CanonicalFormCards::getCardsFormId(
            CanonicalFormCards::handToCanonicalForm(hand)
        );
    }

    uint64_t key = getIntermediateKey(hand, community_cards);
    return getIdMap(stage).at(key);
}

SinglePlayerCanonCache::StageValues SinglePlayerCanonCache::getCanonicalIdsObservedStages(
    const Hand& hand, span<const uint8_t> community_cards, bool skip_preflop
) const {
    bool interm_key_skip_preflop = true;
    StageValues interm_keys =
        getIntermKeysObservedStages(hand, community_cards, interm_key_skip_preflop);

    StageValues canonical_ids;
    if (!skip_preflop) {
        Hand canonical_hand = CanonicalFormCards::handToCanonicalForm(hand);
        canonical_ids.add(
            CanonicalFormCards::getCardsFormId(canonical_hand)
        );
    }
    
    // interm_keys does not include preflop
    for (size_t i = 0; i < interm_keys.n_observed; i++) {
        const IdMap& id_map = getIdMap(Stage(i + 1));
        canonical_ids.add(id_map.at(interm_keys.stage_values[i]));
    }
    return canonical_ids;

    /*
    // direct code - slower

    vector<uint64_t> interm_keys;
    interm_keys.push_back(getIntermediateKey(hand, {}));
    for (size_t i = 3; i <= community_cards.size(); i++) {
        interm_keys.push_back(getIntermediateKey(
            hand, vector<uint8_t>(community_cards.begin(), community_cards.begin() + i)
        ));
    }
    vector<uint64_t> canonical_ids(interm_keys.size());
    for (size_t i = 0; i < interm_keys.size(); i++) {
        canonical_ids[i] = hand_id_to_canonical_id_map_.at(interm_keys[i]);
    }
    return canonical_ids;
    */
}

uint64_t SinglePlayerCanonCache::getIntermediateKey(
    const Hand& hand,
    span<const uint8_t> community_cards
) {
    // sort hand
    uint8_t h0, h1;
    h0 = hand[0];
    h1 = hand[1];
    CanonicalFormCards::sort2(h0, h1);

    // Sort the board in a small stack buffer (<= 5 cards) instead of copying the input vector.
    const size_t n = community_cards.size();
    array<uint8_t, 5> board{};
    for (size_t i = 0; i < n; i++) {
        board[i] = community_cards[i];
    }
    CanonicalFormCards::sortCardsInPlace(board.data(), n);

    // key = h0 * 52 + h1 + sum(community_cards_pow52);
    uint64_t key = h0 * 52 + h1;
    for (size_t i = 0; i < n; i++) {
        key = key * 52 + board[i];
    }
    return key;
}

SinglePlayerCanonCache::StageValues SinglePlayerCanonCache::getIntermKeysObservedStages(
    const Hand& hand,
    span<const uint8_t> community_cards,
    bool skip_preflop
) {
    StageValues keys;

    // sort hand
    uint8_t h0 = hand[0];
    uint8_t h1 = hand[1];
    CanonicalFormCards::sort2(h0, h1);
    uint64_t preflop_key = h0 * 52 + h1;
    if (!skip_preflop) {
        keys.add(preflop_key);
    }

    if (community_cards.size() < 3) {
        return keys;
    }

    // sort flop
    array<uint64_t, 5> cc_b52_coef{};
    // argsort on the flop -> assigining coefficients

    array<uint8_t, 3> argsort = argsort3(
        community_cards[0],
        community_cards[1],
        community_cards[2]
    );

    cc_b52_coef[argsort[0]] = CanonicalFormCards::pow52(2);
    cc_b52_coef[argsort[1]] = CanonicalFormCards::pow52(1);
    cc_b52_coef[argsort[2]] = CanonicalFormCards::pow52(0);

    uint64_t flop_key =
        preflop_key * CanonicalFormCards::pow52(3)
         + community_cards[0] * cc_b52_coef[0]
         + community_cards[1] * cc_b52_coef[1]
         + community_cards[2] * cc_b52_coef[2];
    keys.add(flop_key);

    if (community_cards.size() < 4) {
        return keys;
    }

    // loop for turn and river - indices 3 and 4
    for (size_t card_idx = 3; card_idx < community_cards.size(); card_idx++) {
        // iterate over community cards
        // for all cards smaller, bump their coefficient by 52
        // for all cards greater, bump turn/river coefficient by 52
        uint8_t card = community_cards[card_idx];
        uint64_t card_coef = 1;
        for (size_t i = 0; i < card_idx; i++) {
            if (community_cards[i] < card) {
                cc_b52_coef[i] *= 52;
            } else {
                card_coef *= 52;
            }
        }
        cc_b52_coef[card_idx] = card_coef;

        uint64_t stage_key = preflop_key * CanonicalFormCards::pow52(card_idx + 1);
        for (size_t i = 0; i < card_idx + 1; i++) {
            stage_key += community_cards[i] * cc_b52_coef[i];
        }
        keys.add(stage_key);
    }

    return keys;
}


// ================================================================================================
// CardsClusterKeyFromCanonCache
// ================================================================================================

CardsClusterKeyFromCanonCache::CardsClusterKeyFromCanonCache(
    shared_ptr<const CardsClusterMap> cards_cluster_map,
    shared_ptr<const SinglePlayerCanonCache> single_player_canon_cache
) :
    cards_cluster_map_(std::move(cards_cluster_map)),
    single_player_canon_cache_(std::move(single_player_canon_cache))
{}

CardsClusterKey CardsClusterKeyFromCanonCache::getClusterCardsKey(
    const Hand& hand, span<const uint8_t> community_cards
) const {
    bool skip_preflop = true;
    SinglePlayerCanonCache::StageValues canonical_ids =
        single_player_canon_cache_->getCanonicalIdsObservedStages(
            hand, community_cards, skip_preflop
        );

    // hand is a special case
    // TODO check if dealing with it separately is actually faster

    array<uint32_t, N_BETTING_STAGES> clusters{};
    uint8_t n_clusters = 0;

    uint32_t preflop_cluster = cards_cluster_map_->getPreflopCluster(hand);
    clusters[n_clusters++] = preflop_cluster;

    Stage last_stage = stageFromNCommunityCards(community_cards.size());
    for (Stage s = Stage::FLOP; s <= last_stage; s = Stage(s + 1)) {
        size_t i = size_t(s) - 1;
        clusters[n_clusters++] = cards_cluster_map_->getClusterByKey(
            s, canonical_ids.stage_values[i]
        );
    }
    return CardsClusterKey(span<const uint32_t>(clusters.data(), n_clusters));
}
