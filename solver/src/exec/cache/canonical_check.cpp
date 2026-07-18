// Correctness checks for SinglePlayerCanonCache precompute + lookup consistency.
//
// Usage:
//   cache_canonical_check_solver_exec [--flop As6h7c] [--seed S] [-n N]
// Default flop: As6h7c

#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/canonical_cards_cache.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/hand_range.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <iostream>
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
    vector<uint8_t> canon_cards = CanonicalFormCards::cardsToCanonicalForm(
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

}  // namespace

int main(int argc, char** argv) {
    string flop_str = "As6h7c";
    optional<uint64_t> seed;
    int n_samples = 2000;

    CLI::App app{"SinglePlayerCanonCache precompute/lookup correctness checks"};
    app.add_option("--flop", flop_str, "Flop cards, e.g. As6h7c")
        ->default_val("As6h7c");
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

        return 0;
    } catch (const exception& e) {
        cerr << "FAIL: " << e.what() << endl;
        return 1;
    }
}
