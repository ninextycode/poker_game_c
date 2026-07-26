// Correctness checks for SinglePlayerCanonCache precompute + lookup consistency.
//
// Usage:
//   cache_canonical_check_solver_exec [--flop As6h7c] [--seed S] [-n N]
// Default flop: As6h7c

#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/canonical_cards_cache.h"
#include "solver/round_cards/cards_key_cache_canon.h"
#include "solver/round_cards/cards_key_cache_direct.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/hand_range.h"
#include "solver/straregy_key/cards_cluster_map.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

namespace {

array<uint8_t, 3> parseFlopCards(const vector<string>& flop) {
    if (flop.size() != 1 && flop.size() != 3) {
        throw runtime_error("canonical_check: expected 1 or 3 flop card strings");
    }

    if (flop.size() == 1) {
        const string& flop_str = flop[0];
        vector<string> cards;
        if (flop_str.size() == 6) {
            cards = {
                flop_str.substr(0, 2),
                flop_str.substr(2, 2),
                flop_str.substr(4, 2)
            };
        } else {
            stringstream ss(flop_str);
            string card;
            while (getline(ss, card, ',')) {
                cards.push_back(card);
            }
        }
        return parseFlopCards(cards);
    }

    array<uint8_t, 3> flop_cards;
    for (int i = 0; i < 3; ++i) {
        flop_cards[i] = Card::cardStringToIndex(flop[i]);
    }
    return flop_cards;
}

vector<uint8_t> sortedAllCards(const Hand& hand, const vector<uint8_t>& community_cards) {
    uint8_t h0 = hand[0];
    uint8_t h1 = hand[1];
    CanonicalFormCards::sort2(h0, h1);

    vector<uint8_t> community_sorted = community_cards;
    CanonicalFormCards::sortCardsInPlace(
        community_sorted.data(),
        community_sorted.size()
    );

    vector<uint8_t> all_cards;
    all_cards.push_back(h0);
    all_cards.push_back(h1);
    all_cards.insert(
        all_cards.end(),
        community_sorted.begin(),
        community_sorted.end()
    );
    return all_cards;
}

uint64_t expectedCanonicalId(const Hand& hand, const vector<uint8_t>& community_cards) {
    const vector<uint8_t> all_cards = sortedAllCards(hand, community_cards);
    const HandAndCommunityCards canon_cards = CanonicalFormCards::cardsToCanonicalForm(
        all_cards,
        CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    return CanonicalFormCards::getCardsFormId(
        canon_cards.data(), canon_cards.size()
    );
}

vector<HandRange> makeAllHandsRanges() {
    return {HandRange::createUnifromRange()};
}

void checkPrecomputeAllHands(array<uint8_t, 3> flop_cards) {
    vector<HandRange> player_ranges = makeAllHandsRanges();
    vector<uint8_t> flop_vec{flop_cards[0], flop_cards[1], flop_cards[2]};

    SinglePlayerCanonCache cache;
    cache.precompute(player_ranges, flop_vec);
}

void checkLookupMatchesDirect(
    const SinglePlayerCanonCache& cache,
    const Hand& hand,
    const vector<uint8_t>& community_cards
);

void checkBoardOrderInvariant(
    const SinglePlayerCanonCache& cache,
    const Hand& hand,
    const vector<uint8_t>& community_cards
);

void checkAllHandsFlopStages(
    const SinglePlayerCanonCache& cache,
    const array<uint8_t, 3>& flop_cards
) {
    vector<uint8_t> flop_vec{flop_cards[0], flop_cards[1], flop_cards[2]};
    for (size_t i = 0; i < 1326; ++i) {
        const Hand hand = Hand::from1326Index(i);
        if (hand.intersects(flop_vec)) {
            continue;
        }
        checkLookupMatchesDirect(cache, hand, {});
        checkLookupMatchesDirect(cache, hand, flop_vec);
        checkBoardOrderInvariant(cache, hand, flop_vec);
    }
}

void checkLookupMatchesDirect(
    const SinglePlayerCanonCache& cache,
    const Hand& hand,
    const vector<uint8_t>& community_cards
) {
    const SinglePlayerCanonCache::StageValues interm_keys =
        SinglePlayerCanonCache::getIntermKeysObservedStages(hand, community_cards, false);
    const SinglePlayerCanonCache::StageValues cached_ids =
        cache.getCanonicalIdsObservedStages(hand, community_cards, false);

    if (cached_ids.n_observed != interm_keys.n_observed) {
        throw runtime_error("canonical_check: observed stage count mismatch");
    }

    for (size_t stage_idx = 0; stage_idx < interm_keys.n_observed; ++stage_idx) {
        const size_t n_community = stage_idx == 0 ? 0 : stage_idx + 2;
        vector<uint8_t> prefix;
        if (n_community > 0) {
            prefix.assign(
                community_cards.begin(),
                community_cards.begin() + n_community
            );
        }
        const uint64_t expected_id = expectedCanonicalId(hand, prefix);
        if (cached_ids.stage_values[stage_idx] != expected_id) {
            ostringstream oss;
            oss << "canonical_check: cached canonical id mismatch at stage " << stage_idx
                << " hand=" << hand.toString()
                << " community_size=" << n_community
                << " cached=" << cached_ids.stage_values[stage_idx]
                << " expected=" << expected_id;
            throw runtime_error(oss.str());
        }
    }
}

void checkSampledLookups(
    const SinglePlayerCanonCache& cache,
    CardSampler& sampler,
    int n_samples
) {
    for (int i = 0; i < n_samples; ++i) {
        vector<Hand> hands;
        vector<uint8_t> board;
        sampler.sampleCards(hands, board);
        checkLookupMatchesDirect(cache, hands[0], board);
    }
}

void checkBoardOrderInvariant(
    const SinglePlayerCanonCache& cache,
    const Hand& hand,
    const vector<uint8_t>& community_cards
) {
    const SinglePlayerCanonCache::StageValues base_keys =
        SinglePlayerCanonCache::getIntermKeysObservedStages(hand, community_cards, false);
    const SinglePlayerCanonCache::StageValues base_ids =
        cache.getCanonicalIdsObservedStages(hand, community_cards, false);

    vector<uint8_t> permuted = community_cards;
    mt19937 rng(hash<string>{}(hand.toString()) ^ community_cards.size());
    if (permuted.size() >= 3) {
        shuffle(permuted.begin(), permuted.begin() + 3, rng);
    }
    if (permuted.size() >= 4) {
        shuffle(permuted.begin() + 3, permuted.begin() + 4, rng);
    }
    if (permuted.size() >= 5) {
        shuffle(permuted.begin() + 4, permuted.begin() + 5, rng);
    }

    const SinglePlayerCanonCache::StageValues permuted_keys =
        SinglePlayerCanonCache::getIntermKeysObservedStages(hand, permuted, false);
    const SinglePlayerCanonCache::StageValues permuted_ids =
        cache.getCanonicalIdsObservedStages(hand, permuted, false);

    if (permuted_keys.n_observed != base_keys.n_observed
        || permuted_ids.n_observed != base_ids.n_observed
        || !equal(
            permuted_keys.observed().begin(), permuted_keys.observed().end(), base_keys.observed().begin()
        )
        || !equal(
            permuted_ids.observed().begin(), permuted_ids.observed().end(), base_ids.observed().begin()
        )) {
        throw runtime_error(
            "canonical_check: board card order changed observed-stage keys or canonical ids"
        );
    }
}

void checkClusterKeyEquality(
    const ICardsClusterKeyMap& reference,
    const ICardsClusterKeyMap& direct,
    const Hand& hand,
    const vector<uint8_t>& community_cards
) {
    const CardsClusterKey reference_key =
        reference.getClusterCardsKey(hand, community_cards);
    const CardsClusterKey direct_key =
        direct.getClusterCardsKey(hand, community_cards);
    if (reference_key != direct_key) {
        ostringstream oss;
        oss << "canonical_check: cluster key mismatch hand=" << hand.toString()
            << " community_size=" << community_cards.size();
        throw runtime_error(oss.str());
    }
}

void checkClusterKeysByStagesEquality(
    const ICardsClusterKeyMap& reference,
    const ICardsClusterKeyMap& direct,
    const Hand& hand,
    const vector<uint8_t>& community_cards,
    Stage first_stage,
    Stage last_stage
) {
    const ICardsClusterKeyMap::KeysByStages reference_keys =
        reference.getClusterCardsKeys(hand, community_cards, first_stage, last_stage);
    const ICardsClusterKeyMap::KeysByStages direct_keys =
        direct.getClusterCardsKeys(hand, community_cards, first_stage, last_stage);

    for (Stage stage = first_stage; stage <= last_stage; stage = Stage(stage + 1)) {
        const optional<CardsClusterKey>& reference_stage_key = reference_keys.at(stage);
        const optional<CardsClusterKey>& direct_stage_key = direct_keys.at(stage);
        if (!reference_stage_key.has_value() || !direct_stage_key.has_value()) {
            throw runtime_error("canonical_check: missing stage key in getClusterCardsKeys");
        }
        if (*reference_stage_key != *direct_stage_key) {
            ostringstream oss;
            oss << "canonical_check: getClusterCardsKeys mismatch at stage "
                << to_string(stage) << " hand=" << hand.toString();
            throw runtime_error(oss.str());
        }
    }
}

void checkInvalidBoardSizeBehavior(
    const ICardsClusterKeyMap& reference,
    const ICardsClusterKeyMap& direct,
    const Hand& hand,
    const vector<uint8_t>& community_cards
) {
    auto expect_invalid_argument = [](const auto& fn) {
        try {
            fn();
            throw runtime_error("canonical_check: expected invalid_argument");
        } catch (const invalid_argument&) {
        }
    };

    expect_invalid_argument([&]() {
        reference.getClusterCardsKey(hand, community_cards);
    });
    expect_invalid_argument([&]() {
        direct.getClusterCardsKey(hand, community_cards);
    });
}

void checkMissingEntryBehavior(
    const ICardsClusterKeyMap& reference,
    const ICardsClusterKeyMap& direct,
    const Hand& hand,
    const vector<uint8_t>& community_cards
) {
    auto expect_lookup_failure = [](const auto& fn) {
        try {
            fn();
            throw runtime_error("canonical_check: expected lookup failure");
        } catch (const out_of_range&) {
        } catch (const logic_error&) {
        }
    };

    expect_lookup_failure([&]() {
        reference.getClusterCardsKey(hand, community_cards);
    });
    expect_lookup_failure([&]() {
        direct.getClusterCardsKey(hand, community_cards);
    });
}

void checkDirectCacheMapSizes(const CardsClusterKeyDirectCache& direct_cache) {
    for (Stage stage = Stage::FLOP; stage <= Stage::RIVER; stage = Stage(stage + 1)) {
        if (direct_cache.getClusterMap(stage).empty()) {
            ostringstream oss;
            oss << "canonical_check: direct cache map is empty at stage "
                << to_string(stage);
            throw runtime_error(oss.str());
        }
    }
}

void checkClusterKeyBoardOrderInvariant(
    const ICardsClusterKeyMap& reference,
    const ICardsClusterKeyMap& direct,
    const Hand& hand,
    const vector<uint8_t>& community_cards
) {
    vector<uint8_t> permuted = community_cards;
    mt19937 rng(hash<string>{}(hand.toString()) ^ community_cards.size());
    if (permuted.size() >= 3) {
        shuffle(permuted.begin(), permuted.begin() + 3, rng);
    }
    if (permuted.size() >= 4) {
        shuffle(permuted.begin() + 3, permuted.begin() + 4, rng);
    }
    if (permuted.size() >= 5) {
        shuffle(permuted.begin() + 4, permuted.begin() + 5, rng);
    }

    checkClusterKeyEquality(reference, direct, hand, community_cards);
    checkClusterKeyEquality(reference, direct, hand, permuted);
}

void checkAllHandsClusterKeys(
    const ICardsClusterKeyMap& reference,
    const ICardsClusterKeyMap& direct,
    const array<uint8_t, 3>& flop_cards
) {
    vector<uint8_t> flop_vec{flop_cards[0], flop_cards[1], flop_cards[2]};
    for (size_t i = 0; i < 1326; ++i) {
        const Hand hand = Hand::from1326Index(i);
        if (hand.intersects(flop_vec)) {
            checkMissingEntryBehavior(reference, direct, hand, flop_vec);
            continue;
        }

        checkClusterKeyEquality(reference, direct, hand, {});
        checkClusterKeyEquality(reference, direct, hand, flop_vec);
        checkClusterKeysByStagesEquality(
            reference, direct, hand, flop_vec, Stage::PREFLOP, Stage::RIVER
        );
        checkClusterKeysByStagesEquality(
            reference, direct, hand, flop_vec, Stage::FLOP, Stage::TURN
        );
        checkClusterKeysByStagesEquality(
            reference, direct, hand, flop_vec, Stage::TURN, Stage::RIVER
        );
        checkClusterKeyBoardOrderInvariant(reference, direct, hand, flop_vec);
    }
}

void checkSampledClusterKeys(
    const ICardsClusterKeyMap& reference,
    const ICardsClusterKeyMap& direct,
    CardSampler& sampler,
    int n_samples
) {
    for (int i = 0; i < n_samples; ++i) {
        vector<Hand> hands;
        vector<uint8_t> board;
        sampler.sampleCards(hands, board);
        checkClusterKeyEquality(reference, direct, hands[0], board);
        checkClusterKeysByStagesEquality(
            reference, direct, hands[0], board, Stage::PREFLOP, Stage::RIVER
        );
        checkClusterKeyBoardOrderInvariant(reference, direct, hands[0], board);
    }
}

}  // namespace

int main(int argc, char** argv) {
    string flop_str = "As6h7c";
    string clusters_dir = "data/clusters";
    optional<uint64_t> seed;
    int n_samples = 2000;

    CLI::App app{"SinglePlayerCanonCache precompute/lookup correctness checks"};
    app.add_option("--flop", flop_str, "Flop cards, e.g. As6h7c")
        ->default_val("As6h7c");
    app.add_option(
        "-c,--clusters",
        clusters_dir,
        "Cluster maps directory for CardsClusterKeyDirectCache comparison"
    )->default_val("data/clusters");
    app.add_option("--seed", seed, "CardSampler RNG seed (random if omitted)");
    app.add_option("-n,--samples", n_samples, "Sampled lookup checks after precompute")
        ->check(CLI::PositiveNumber);
    CLI11_PARSE(app, argc, argv);

    try {
        const array<uint8_t, 3> flop_cards = parseFlopCards({flop_str});
        const uint64_t sampler_seed = seed.value_or(random_device{}());

        cout << "Running SinglePlayerCanonCache precompute (all 1326 hands, flop)...\n";
        checkPrecomputeAllHands(flop_cards);
        cout << "OK: precompute completed without canonical mapping conflicts\n";

        vector<HandRange> player_ranges = makeAllHandsRanges();
        vector<uint8_t> flop_vec{flop_cards[0], flop_cards[1], flop_cards[2]};

        SinglePlayerCanonCache cache;
        cache.precompute(player_ranges, flop_vec);

        checkAllHandsFlopStages(cache, flop_cards);
        cout << "OK: all non-conflicting hands match at hand-only and flop stages\n";

        CardSampler sampler(1, sampler_seed);
        sampler.freezeFlop(flop_cards);
        checkSampledLookups(cache, sampler, n_samples);
        cout << "OK: " << n_samples << " sampled turn/river lookups match direct canonical ids\n";

        for (int i = 0; i < n_samples; ++i) {
            vector<Hand> hands;
            vector<uint8_t> board;
            sampler.sampleCards(hands, board);
            checkBoardOrderInvariant(cache, hands[0], board);
        }
        cout << "OK: board order invariance holds for " << n_samples << " samples\n";

        if (!filesystem::is_directory(clusters_dir)) {
            throw runtime_error(
                "canonical_check: clusters directory does not exist: " + clusters_dir
            );
        }

        cout << "Running CardsClusterKeyDirectCache comparison...\n";
        CardsClusterMap cards_cluster_map =
            CardsClusterMap::readCardsClusterMap(filesystem::path(clusters_dir));

        shared_ptr<const CardsClusterMap> cluster_map_ptr =
            make_shared<CardsClusterMap>(cards_cluster_map);
        shared_ptr<const SinglePlayerCanonCache> canonical_cache_ptr =
            make_shared<SinglePlayerCanonCache>(cache);
        CardsClusterKeyFromCanonCache reference(cluster_map_ptr, canonical_cache_ptr);
        CardsClusterKeyDirectCache direct(cards_cluster_map, cache);

        checkDirectCacheMapSizes(direct);
        for (Stage stage = Stage::FLOP; stage <= Stage::RIVER; stage = Stage(stage + 1)) {
            const CardsClusterKeyDirectCache::ClusterMap& cluster_map =
                direct.getClusterMap(stage);
            cout << "  direct " << to_string(stage) << " map: size="
                 << cluster_map.size() << " capacity=" << cluster_map.capacity() << "\n";
        }

        const Hand sample_hand = Hand::from1326Index(0);
        checkInvalidBoardSizeBehavior(reference, direct, sample_hand, {0});
        checkInvalidBoardSizeBehavior(
            reference, direct, sample_hand, {0, 1, 2, 3, 4, 5}
        );

        checkAllHandsClusterKeys(reference, direct, flop_cards);
        cout << "OK: all non-conflicting hands match cluster keys (preflop/flop stages)\n";

        CardSampler cluster_sampler(1, sampler_seed);
        cluster_sampler.freezeFlop(flop_cards);
        checkSampledClusterKeys(reference, direct, cluster_sampler, n_samples);
        cout << "OK: " << n_samples
             << " sampled turn/river cluster keys match reference cache\n";

        return 0;
    } catch (const exception& e) {
        cerr << "FAIL: " << e.what() << endl;
        return 1;
    }
}
