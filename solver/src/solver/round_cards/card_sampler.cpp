#include "solver/round_cards/card_sampler.h"
#include <array>
#include <bit>
#include <immintrin.h>
#include <stdexcept>
#include <utility>
#include <vector>


// ================================================================================================
// SimpleCardSampler
// ================================================================================================

SimpleCardSampler::SimpleCardSampler(uint64_t seed)
    : rng_(seed), deck_bits_(kFullDeck) {}

void SimpleCardSampler::seed(uint64_t s) {
    rng_ = rng::SplitMix64(s);
}

void SimpleCardSampler::burnCard(uint8_t card) {
    uint64_t bit = 1ULL << card;
    if ((deck_bits_ & bit) == 0) {
        throw invalid_argument("SimpleCardSampler::burnCard: card is already unavailable");
    }
    deck_bits_ &= ~bit;
}

void SimpleCardSampler::burnCards(span<const uint8_t> cards) {
    for (uint8_t card : cards) {
        burnCard(card);
    }
}

void SimpleCardSampler::resetCard(uint8_t card) {
    if (card >= 52) {
        throw out_of_range("SimpleCardSampler::resetCard: card out of range");
    }
    deck_bits_ |= (1ULL << card);
}

void SimpleCardSampler::resetCards(span<const uint8_t> cards) {
    for (uint8_t card : cards) {
        resetCard(card);
    }
}

void SimpleCardSampler::resetAllCards() {
    deck_bits_ = kFullDeck;
}

unsigned SimpleCardSampler::cardsRemaining() const {
    return unsigned(popcount(deck_bits_));
}

uint8_t SimpleCardSampler::sampleRandomCard(bool burn) {
    uint64_t n = uint64_t(popcount(deck_bits_));
    if (n == 0) {
        throw runtime_error("SimpleCardSampler: deck is empty");
    }
    uint64_t k = rng_.uniformUint(n);
    // deposit a single 1-bit into the k-th set position of the deck mask
    uint64_t bit = _pdep_u64(1ULL << k, deck_bits_);
    if (burn) {
        // move the bit corresponding to the sampled cards from 1 to 0
        deck_bits_ ^= bit;
    }
    return uint8_t(countr_zero(bit));
}

void SimpleCardSampler::sampleCards(span<uint8_t> cards, bool burn) {
    if (burn && cards.size() > cardsRemaining()) {
        throw invalid_argument("SimpleCardSampler::sampleCards: not enough cards remaining");
    }
    for (uint8_t& card : cards) {
        card = sampleRandomCard(burn);
    }
}


// ================================================================================================
// CardSampler
// ================================================================================================

bool CardSampler::areHandsDisjoint(
    const vector<Hand>& hands,
    const vector<bool>& check_hand_mask
) {
    if (hands.size() != check_hand_mask.size()) {
        throw invalid_argument(
            "CardSampler::areHandsDisjoint: hands / check_hand_mask size mismatch"
        );
    }
    array<bool, 52> used{};
    for (size_t seat = 0; seat < hands.size(); ++seat) {
        if (!check_hand_mask[seat]) { continue; }

        const Hand& hand = hands[seat];
        for (uint8_t card : {hand[0], hand[1]}) {
            if (used[card]) { return false; }
            used[card] = true;
        }
    }
    return true;
}


void CardSampler::markDead(array<bool, 52>& dead, uint8_t card) {
    if (dead[card]) {
        throw invalid_argument("CardSampler::markDead: duplicate card");
    }
    dead[card] = true;
}

CardSampler::CardSampler(int n_players, uint64_t seed)
    : CardSampler(vector<optional<HandRange>>(n_players, HandRange::createUnifromRange()), seed) {
}

CardSampler::CardSampler(
    vector<optional<HandRange>> player_ranges,
    uint64_t seed
) :
    rng_(seed),
    player_ranges_(std::move(player_ranges)),
    n_players_(player_ranges_.size()),
    n_frozen_players_(0),
    n_ranged_players_(0),
    n_uniform_players_(0),
    n_alive_players_(0),
    n_dead_players_(0),
    first_ranged_player_(-1)
{
    if (player_ranges_.size() > 10) {
        throw invalid_argument("CardSampler: number of players must be at most 10");
    }
    
    frozen_hands_.assign(static_cast<size_t>(n_players_), nullopt);

    setHandsCounts();
    rebuildDeadMap();
}

void CardSampler::setDeadCards(const vector<uint8_t>& dead_cards) {
    dead_cards_ = dead_cards;
    rebuildDeadMap();
}

void CardSampler::rebuildDeadMap() {
    dead_map_.fill(false);
    for (uint8_t card : dead_cards_) {
        markDead(dead_map_, card);
    }
    for (const optional<Hand>& fixed : frozen_hands_) {
        if (fixed) {
            markDead(dead_map_, (*fixed)[0]);
            markDead(dead_map_, (*fixed)[1]);
        }
    }
    if (frozen_flop_) {
        for (uint8_t card : *frozen_flop_) {
            markDead(dead_map_, card);
        }
    }
    if (frozen_turn_) {
        markDead(dead_map_, *frozen_turn_);
    }
    if (frozen_river_) {
        markDead(dead_map_, *frozen_river_);
    }
}

void CardSampler::setHandsCounts() {
    n_frozen_players_ = 0;
    n_ranged_players_ = 0;
    n_uniform_players_ = 0;
    n_dead_players_ = 0;
    n_alive_players_ = 0;
    first_ranged_player_ = -1;

    for (int seat = 0; seat < n_players_; ++seat) {
        if (frozen_hands_[seat]) {
            ++n_frozen_players_;
        } else {
            if (player_ranges_[seat]) {
                if (player_ranges_[seat]->isUniform()) {
                    ++n_uniform_players_;
                } else {
                    ++n_ranged_players_;
                    if (first_ranged_player_ == -1) {
                        first_ranged_player_ = seat;
                    }
                }
            } else {
                ++n_dead_players_;
            }
        }
    }

    n_alive_players_ = n_players_ - n_dead_players_;
}

void CardSampler::seed(uint64_t s) {
    rng_ = rng::SplitMix64(s);
}

void CardSampler::freezeCards(
    const vector<Hand>& hands,
    const vector<uint8_t>& community_cards
) {
    if (int(hands.size()) != n_players_) {
        throw invalid_argument("CardSampler::freezeCards: hands size mismatch");
    }

    for (int player_idx = 0; player_idx < n_players_; ++player_idx) {
        if (hands[player_idx] != EMPTY_HAND) {
            frozen_hands_[player_idx] = hands[player_idx];
        }
    }
    if (community_cards.size() >= 3) {
        frozen_flop_ = {community_cards[0], community_cards[1], community_cards[2]};
    }
    if (community_cards.size() >= 4) {
        frozen_turn_ = community_cards[3];
    }
    if (community_cards.size() == 5) {
        frozen_river_ = community_cards[4];
    } else if (community_cards.size() > 5) {
        throw invalid_argument("CardSampler::freezeCards: community_cards must have size at most 5");
    }

    rebuildDeadMap();
    setHandsCounts();
}

void CardSampler::freezeHand(int player_idx, const Hand& hand) {
    if (player_idx < 0 || player_idx >= n_players_) {
        throw invalid_argument("CardSampler::freezeHand: player_idx out of range");
    }
    frozen_hands_[player_idx] = hand;
    rebuildDeadMap();
    setHandsCounts();
}

void CardSampler::freezeFlop(const array<uint8_t, 3>& flop) {
    frozen_flop_ = flop;
    rebuildDeadMap();
}

void CardSampler::freezeTurn(uint8_t turn) {
    frozen_turn_ = turn;
    rebuildDeadMap();
}

void CardSampler::freezeRiver(uint8_t river) {
    frozen_river_ = river;
    rebuildDeadMap();
}

void CardSampler::unfreezeAll() {
    for (optional<Hand>& h : frozen_hands_) {
        h.reset();
    }
    frozen_flop_.reset();
    frozen_turn_.reset();
    frozen_river_.reset();
    rebuildDeadMap();
    setHandsCounts();
}

bool CardSampler::handUsesDeadCard(const Hand& hand, const array<bool, 52>& dead) {
    return dead[hand[0]] || dead[hand[1]];
}

Hand CardSampler::sampleHand(const HandRange& range, const array<bool, 52>& dead) {
    double total = 0.0;
    for (size_t index = 0; index < 1326; ++index) {
        const Hand candidate = Hand::from1326Index(index);
        if (handUsesDeadCard(candidate, dead)) {
            continue;
        }
        total += range.getWeightByIndex(index);
    }
    if (total <= 0.0) {
        throw runtime_error(
            "CardSampler::sampleHand: no hand left after masking to frozen cards"
        );
    }

    double pick = rng_.uniform01() * total;
    for (size_t index = 0; index < 1326; ++index) {
        const Hand candidate = Hand::from1326Index(index);
        if (handUsesDeadCard(candidate, dead)) {
            continue;
        }
        const double w = range.getWeightByIndex(index);
        if (w <= 0.0) {
            continue;
        }
        pick -= w;
        if (pick <= 0.0) {
            return candidate;
        }
    }
    throw runtime_error("CardSampler::sampleHand: internal error");
}

Hand CardSampler::sampleUniformHand(const array<bool, 52>& dead) {
    int feasible_count = 0;
    for (size_t index = 0; index < 1326; ++index) {
        const Hand candidate = Hand::from1326Index(index);
        if (!handUsesDeadCard(candidate, dead)) {
            ++feasible_count;
        }
    }
    if (feasible_count == 0) {
        throw runtime_error(
            "CardSampler::sampleUniformHand: no hand avoids frozen cards"
        );
    }

    int which = static_cast<int>(rng_.uniform01() * static_cast<double>(feasible_count));
    if (which >= feasible_count) {
        which = feasible_count - 1;
    }

    for (size_t index = 0; index < 1326; ++index) {
        const Hand candidate = Hand::from1326Index(index);
        if (handUsesDeadCard(candidate, dead)) {
            continue;
        }
        if (which == 0) {
            return candidate;
        }
        --which;
    }

    throw runtime_error("CardSampler::sampleUniformHand: internal error");
}


void CardSampler::sampleHands(vector<Hand>& hands) {
    array<bool, 52> dead = dead_map_;
    sampleHands(dead, hands);
}


void CardSampler::sampleHands(array<bool, 52>& dead, vector<Hand>& hands) {
    hands.assign(n_players_, EMPTY_HAND);

    setFrozenHands(hands);

    if (n_uniform_players_ == n_players_) {
        sampleHandsUniform(dead, hands);
    } else if (n_frozen_players_ == n_players_) {
        assignHandsFrozen(hands);
    } else if (n_ranged_players_ == 1) {
        sampleHandsOneRangeRestUniform(dead, hands);
    } else {
        sampleHandsProductReject(dead, hands);
    }
}

void CardSampler::sampleCommunityCards(vector<uint8_t>& community_cards) {
    if (n_frozen_players_ != n_alive_players_) {
        throw runtime_error(
            "CardSampler::sampleCommunityCards: expected all hands to be frozen"
        );
    }
    sampleCommunityInternal(dead_map_, community_cards);
}

void CardSampler::sampleCards(vector<Hand>& hands, vector<uint8_t>& community_cards) {
    array<bool, 52> dead = dead_map_;
    sampleHands(dead, hands);
    sampleCommunityInternal(dead, community_cards);
}


void CardSampler::setFrozenHands(vector<Hand>& hands) {
    for (int seat = 0; seat < n_players_; ++seat) {
        if (frozen_hands_[seat]) {
            hands[seat] = *frozen_hands_[seat];
        }
    }
}

// Assign frozen hands to the hands vector, no sampling
void CardSampler::assignHandsFrozen(
    vector<Hand>& hands
) {
    for (int seat = 0; seat < n_players_; ++seat) {
        if (frozen_hands_[seat]) {
            hands[seat] = *frozen_hands_[seat];
        } else {
            throw runtime_error(
                "CardSampler::assignHandsFrozen: expected all hands to be frozen"
            );
        }
    }
}

// One joint uniform deal: shuffle the live deck, then deal player hands and any unfrozen
// board streets in order.
// dead array gets updated in place with the dead cards
void CardSampler::sampleHandsUniform(
    array<bool, 52>& dead,
    vector<Hand>& hands
) {
    for (int seat = 0; seat < n_players_; ++seat) {
        if (frozen_hands_[seat]) { continue; }
        if (player_ranges_[seat].has_value()) {
            hands[seat] = sampleUniformHand(dead);
            markDead(dead, hands[seat][0]);
            markDead(dead, hands[seat][1]);
        }
    }
}

// Restricted seat: weighted marginal restricted to frozen cards (zero bad combos, renormalize).
// Other seats: uniform over the remaining deck (one shuffle, deal in order).
// dead array gets updated in place with the dead cards
void CardSampler::sampleHandsOneRangeRestUniform(
    array<bool, 52>& dead,
    vector<Hand>& hands
) {

    if (first_ranged_player_ < 0) {
        throw runtime_error(
            "CardSampler::sampleHandsOneRangeRestUniform: no non-uniform range seat"
        );
    }

    const HandRange& range = *player_ranges_[first_ranged_player_];
    hands[first_ranged_player_] = sampleHand(range, dead);
    markDead(dead, hands[first_ranged_player_][0]);
    markDead(dead, hands[first_ranged_player_][1]);

    for (int seat = 0; seat < n_players_; ++seat) {
        if (frozen_hands_[seat]) {
            continue;
        }
        if (seat == first_ranged_player_) {
            continue;
        }
        if (!player_ranges_[seat].has_value()) {
            continue;
        }
        if (!player_ranges_[seat]->isUniform()) {
            throw runtime_error(
                "CardSampler::sampleHandsOneRangeRestUniform: expected at most one weighted seat"
            );
        }

        hands[seat] = sampleUniformHand(dead);
        markDead(dead, hands[seat][0]);
        markDead(dead, hands[seat][1]);
    }
}

// Frozen hands are fixed and already in dead. Seats with a non-uniform HandRange draw
// conditioned on the dead set; rejection enforces pairwise disjointness only among
// non-uniform ranged draws.
// uniform ranged seats are uniform over the remaining deck 
// no rejection among uniform ranged draws
// dead array gets updated in place with the dead cards
void CardSampler::sampleHandsProductReject(
    array<bool, 52>& dead,
    vector<Hand>& hands
) {
    constexpr int k_max_attempts = 500000;

    vector<bool> is_frozen(n_players_);
    vector<bool> has_non_uniform_range(n_players_);
    for (int seat = 0; seat < n_players_; ++seat) {
        is_frozen[seat] = (frozen_hands_[seat] != nullopt);
        has_non_uniform_range[seat] = 
            !is_frozen[seat] 
            && player_ranges_[seat].has_value()
            && !player_ranges_[seat]->isUniform();
    }

    bool success = false;

    for (int attempt = 0; attempt < k_max_attempts; ++attempt) {
        for (int seat = 0; seat < n_players_; ++seat) {
            if (is_frozen[seat]) {
                hands[seat] = *frozen_hands_[seat];
                continue;
            }
            if (has_non_uniform_range[seat]) {
                hands[seat] = sampleHand(*player_ranges_[seat], dead);
            }
        }

        if (areHandsDisjoint(hands, has_non_uniform_range)) { 
            success = true;
            break;
        }
    }

    if (!success) {
        throw runtime_error(
            "CardSampler::sampleRoundCardsProductReject: could not sample disjoint hands"
        );
    }

    for (int seat = 0; seat < n_players_; ++seat) {
        if (is_frozen[seat]) { continue; } // frozen hands are already in dead_before_hands
        if (has_non_uniform_range[seat]) {
            markDead(dead, hands[seat][0]);
            markDead(dead, hands[seat][1]);
        }
    }

    // sample remaining uniform-range seats over the remaining deck (non-uniform already set)
    for (int seat = 0; seat < n_players_; ++seat) {
        if (
            !is_frozen[seat]
            && player_ranges_[seat].has_value()
            && player_ranges_[seat]->isUniform()
        ) {
            hands[seat] = sampleUniformHand(dead);
            markDead(dead, hands[seat][0]);
            markDead(dead, hands[seat][1]);
        }
    }
}


void CardSampler::sampleCommunityInternal(array<bool, 52>& dead, vector<uint8_t>& community_cards) {
    community_cards.resize(5);
    if (frozen_flop_) {
        const array<uint8_t, 3>& flop = *frozen_flop_;
        community_cards[0] = flop[0];
        community_cards[1] = flop[1];
        community_cards[2] = flop[2];
    } else {
        community_cards[0] = sampleRandomCard(dead);
        markDead(dead, community_cards[0]);
        community_cards[1] = sampleRandomCard(dead);
        markDead(dead, community_cards[1]);
        community_cards[2] = sampleRandomCard(dead);
        markDead(dead, community_cards[2]);
    }

    if (frozen_turn_) {
        community_cards[3] = *frozen_turn_;
    } else {
        community_cards[3] = sampleRandomCard(dead);
        markDead(dead, community_cards[3]);
    }

    if (frozen_river_) {
        community_cards[4] = *frozen_river_;
    } else {
        community_cards[4] = sampleRandomCard(dead);
        markDead(dead, community_cards[4]);
    }
}

uint8_t CardSampler::sampleRandomCard(const array<bool, 52>& dead) {
    int n_live = 0;
    for (uint8_t card = 0; card < 52; ++card) {
        if (!dead[card]) {
            ++n_live;
        }
    }
    if (n_live == 0) {
        throw logic_error("CardSampler::sampleRandomCard: no cards left");
    }

    int pick = static_cast<int>(rng_.uniform01() * static_cast<double>(n_live));
    if (pick >= n_live) { pick = n_live - 1; }

    int live_idx = 0;
    for (uint8_t card = 0; card < 52; ++card) {
        if (dead[card]) {
            continue;
        }
        if (live_idx == pick) {
            return card;
        }
        ++live_idx;
    }

    throw runtime_error("CardSampler::sampleRandomCard: internal error");
}
