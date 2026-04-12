#include "solver/round_cards/card_sampler.h"
#include <array>
#include <stdexcept>
#include <utility>
#include <vector>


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

void CardSampler::rebuildFrozenDead() {
    frozen_dead_.fill(false);
    for (const optional<Hand>& fixed : frozen_hands_) {
        if (fixed) {
            markDead(frozen_dead_, (*fixed)[0]);
            markDead(frozen_dead_, (*fixed)[1]);
        }
    }
    if (frozen_) {
        for (uint8_t card : *frozen_) {
            markDead(frozen_dead_, card);
        }
    }
    if (frozen_turn_) {
        markDead(frozen_dead_, *frozen_turn_);
    }
    if (frozen_river_) {
        markDead(frozen_dead_, *frozen_river_);
    }
}

CardSampler::CardSampler(int n_players, uint64_t seed)
    : CardSampler(vector<optional<HandRange>>(n_players, nullopt), seed) {
}

CardSampler::CardSampler(vector<optional<HandRange>> player_ranges, uint64_t seed)
    : rng_(seed),
      player_ranges_(std::move(player_ranges)),
      n_players_(player_ranges_.size()) {
    if (player_ranges_.size() > 10) {
        throw invalid_argument("CardSampler: number of players must be at most 10");
    }
    frozen_hands_.assign(static_cast<size_t>(n_players_), nullopt);
    rebuildFrozenDead();
}

void CardSampler::seed(uint64_t s) {
    rng_ = rng::SplitMix64(s);
}

void CardSampler::freezeHand(int player_idx, const Hand& hand) {
    if (player_idx < 0 || player_idx >= n_players_) {
        throw invalid_argument("CardSampler::freezeHand: player_idx out of range");
    }
    frozen_hands_[player_idx] = hand;
    rebuildFrozenDead();
}

void CardSampler::freezeFlop(const array<uint8_t, 3>& flop) {
    frozen_ = flop;
    rebuildFrozenDead();
}

void CardSampler::freezeTurn(uint8_t turn) {
    frozen_turn_ = turn;
    rebuildFrozenDead();
}

void CardSampler::freezeRiver(uint8_t river) {
    frozen_river_ = river;
    rebuildFrozenDead();
}

void CardSampler::unfreezeAll() {
    for (optional<Hand>& h : frozen_hands_) {
        h.reset();
    }
    frozen_.reset();
    frozen_turn_.reset();
    frozen_river_.reset();
    rebuildFrozenDead();
}

bool CardSampler::handUsesDeadCard(const Hand& hand, const array<bool, 52>& dead) {
    return dead[hand[0]] || dead[hand[1]];
}

Hand CardSampler::sampleHandNoDead(const HandRange& range, const array<bool, 52>& dead) {
    double total = 0.0;
    for (size_t index = 0; index < 1326; ++index) {
        const Hand candidate = HandRange::getHandByIndex(index);
        if (handUsesDeadCard(candidate, dead)) {
            continue;
        }
        total += range.getWeightByIndex(index);
    }
    if (total <= 0.0) {
        throw runtime_error(
            "CardSampler::sampleHandNoDead: no hand left after masking to frozen cards"
        );
    }

    double pick = rng_.uniform01() * total;
    for (size_t index = 0; index < 1326; ++index) {
        const Hand candidate = HandRange::getHandByIndex(index);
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
    throw runtime_error("CardSampler::sampleHandNoDead: internal error");
}

Hand CardSampler::sampleUniformHandNoDead(const array<bool, 52>& dead) {
    int feasible_count = 0;
    for (size_t index = 0; index < 1326; ++index) {
        const Hand candidate = HandRange::getHandByIndex(index);
        if (!handUsesDeadCard(candidate, dead)) {
            ++feasible_count;
        }
    }
    if (feasible_count == 0) {
        throw runtime_error(
            "CardSampler::sampleUniformHandNoDead: no hand avoids frozen cards"
        );
    }

    int which = static_cast<int>(rng_.uniform01() * static_cast<double>(feasible_count));
    if (which >= feasible_count) {
        which = feasible_count - 1;
    }

    for (size_t index = 0; index < 1326; ++index) {
        const Hand candidate = HandRange::getHandByIndex(index);
        if (handUsesDeadCard(candidate, dead)) {
            continue;
        }
        if (which == 0) {
            return candidate;
        }
        --which;
    }

    throw runtime_error("CardSampler::sampleUniformHandNoDead: internal error");
}

void CardSampler::sampleCommunityNoDead(array<bool, 52>& dead, array<uint8_t, 5>& board) {
    if (frozen_) {
        const array<uint8_t, 3>& flop = *frozen_;
        board[0] = flop[0];
        board[1] = flop[1];
        board[2] = flop[2];
    } else {
        board[0] = sampleRandomCard(dead);
        markDead(dead, board[0]);
        board[1] = sampleRandomCard(dead);
        markDead(dead, board[1]);
        board[2] = sampleRandomCard(dead);
        markDead(dead, board[2]);
    }

    if (frozen_turn_) {
        board[3] = *frozen_turn_;
    } else {
        board[3] = sampleRandomCard(dead);
        markDead(dead, board[3]);
    }

    if (frozen_river_) {
        board[4] = *frozen_river_;
    } else {
        board[4] = sampleRandomCard(dead);
        markDead(dead, board[4]);
    }
}

// One joint uniform deal: shuffle the live deck, then deal player hands and any unfrozen
// board streets in order.
void CardSampler::sampleRoundCardsUniform(
    const array<bool, 52>& dead_before_hands,
    vector<Hand>& hands,
    array<uint8_t, 5>& community_cards
) {
    int hand_cards_to_draw = 0;
    for (int seat = 0; seat < n_players_; ++seat) {
        if (!frozen_hands_[seat]) {
            hand_cards_to_draw += 2;
        }
    }

    int board_cards_to_draw = 0;
    if (!frozen_) {
        board_cards_to_draw += 3;
    }
    if (!frozen_turn_) {
        board_cards_to_draw += 1;
    }
    if (!frozen_river_) {
        board_cards_to_draw += 1;
    }

    const int draw_count = hand_cards_to_draw + board_cards_to_draw;

    array<uint8_t, 52> deck{};
    uint8_t deck_size = 0;
    for (uint8_t card = 0; card < 52; ++card) {
        if (!dead_before_hands[card]) {
            deck[deck_size++] = card;
        }
    }

    if (static_cast<int>(deck_size) < draw_count) {
        throw logic_error("CardSampler::sampleRoundCardsUniform: not enough live cards");
    }

    for (int i = 0; i < draw_count; ++i) {
        const uint32_t span = static_cast<uint32_t>(deck_size) - static_cast<uint32_t>(i);
        const uint32_t j =
            i + static_cast<uint32_t>(rng_.uniform01() * static_cast<double>(span));
        std::swap(deck[i], deck[j]);
    }

    int next = 0;

    for (int seat = 0; seat < n_players_; ++seat) {
        if (frozen_hands_[seat]) { continue; }
        hands[seat] = Hand{deck[next], deck[next + 1]};
        next += 2;
    }

    if (!frozen_) {
        community_cards[0] = deck[next++];
        community_cards[1] = deck[next++];
        community_cards[2] = deck[next++];
    } else {
        const array<uint8_t, 3>& flop = *frozen_;
        community_cards[0] = flop[0];
        community_cards[1] = flop[1];
        community_cards[2] = flop[2];
    }

    if (!frozen_turn_) {
        community_cards[3] = deck[next++];
    } else {
        community_cards[3] = *frozen_turn_;
    }

    if (!frozen_river_) {
        community_cards[4] = deck[next++];
    } else {
        community_cards[4] = *frozen_river_;
    }
}

// Restricted seat: weighted marginal restricted to frozen cards (zero bad combos, renormalize).
// Other seats: uniform over the remaining deck (one shuffle, deal in order).
void CardSampler::sampleRoundCardsOneRangeRestUniform(
    const array<bool, 52>& dead_before_hands,
    int restricted_seat,
    vector<Hand>& hands,
    array<uint8_t, 5>& community_cards
) {
    array<bool, 52> dead = dead_before_hands;

    const HandRange& range = *player_ranges_[restricted_seat];
    hands[restricted_seat] = sampleHandNoDead(range, dead_before_hands);
    markDead(dead, hands[restricted_seat][0]);
    markDead(dead, hands[restricted_seat][1]);

    int uniform_hand_cards = 0;
    for (int seat = 0; seat < n_players_; ++seat) {
        if (frozen_hands_[seat]) {
            continue;
        }
        if (seat == restricted_seat) {
            continue;
        }
        uniform_hand_cards += 2;
    }

    array<uint8_t, 52> deck{};
    uint8_t deck_size = 0;
    for (uint8_t card = 0; card < 52; ++card) {
        if (!dead[card]) {
            deck[deck_size++] = card;
        }
    }

    if (static_cast<int>(deck_size) < uniform_hand_cards) {
        throw logic_error("CardSampler::sampleRoundCardsOneRangeRestUniform: not enough live cards");
    }

    for (int i = 0; i < uniform_hand_cards; ++i) {
        const uint32_t span = static_cast<uint32_t>(deck_size) - static_cast<uint32_t>(i);
        const uint32_t j =
            i + static_cast<uint32_t>(rng_.uniform01() * static_cast<double>(span));
        std::swap(deck[i], deck[j]);
    }

    int next = 0;
    for (int seat = 0; seat < n_players_; ++seat) {
        if (frozen_hands_[static_cast<size_t>(seat)]) {
            continue;
        }
        if (seat == restricted_seat) {
            continue;
        }
        hands[static_cast<size_t>(seat)] =
            Hand{deck[static_cast<size_t>(next)], deck[static_cast<size_t>(next + 1)]};
        next += 2;
    }

    for (int seat = 0; seat < n_players_; ++seat) {
        markDead(dead, hands[static_cast<size_t>(seat)][0]);
        markDead(dead, hands[static_cast<size_t>(seat)][1]);
    }

    sampleCommunityNoDead(dead, community_cards);
}

// Frozen hands are fixed and already in dead_before_hands. Seats with a HandRange draw
// conditioned on the dead set; rejection enforces pairwise disjointness only among
// non-nullopt draws.
// nullopt seats are uniform over the remaining deck after those
// hands are fixed (no rejection among nullopt draws).
void CardSampler::sampleRoundCardsProductReject(
    const array<bool, 52>& dead_before_hands,
    vector<Hand>& hands,
    array<uint8_t, 5>& community_cards
) {
    constexpr int k_max_attempts = 500000;

    vector<bool> is_frozen(static_cast<size_t>(n_players_));
    vector<bool> has_range(static_cast<size_t>(n_players_));
    for (int seat = 0; seat < n_players_; ++seat) {
        is_frozen[seat] = (frozen_hands_[seat] != nullopt);
        has_range[seat] = !is_frozen[seat] && (player_ranges_[seat] != nullopt);
    }

    bool success = false;

    for (int attempt = 0; attempt < k_max_attempts; ++attempt) {
        for (int seat = 0; seat < n_players_; ++seat) {
            if (is_frozen[seat]) {
                hands[seat] = *frozen_hands_[seat];
                continue;
            }
            if (has_range[seat]) {
                hands[seat] = sampleHandNoDead(*player_ranges_[seat], dead_before_hands);
            }
        }

        if (areHandsDisjoint(hands, has_range)) { 
            success = true;
            break;
        }
    }

    if (!success) {
        throw runtime_error(
            "CardSampler::sampleRoundCardsProductReject: could not sample disjoint hands"
        );
    }

    array<bool, 52> dead = dead_before_hands;
    for (int seat = 0; seat < n_players_; ++seat) {
        if (is_frozen[seat]) { continue; } // frozen hands are already in dead_before_hands
        if (has_range[seat]) {
            markDead(dead, hands[seat][0]);
            markDead(dead, hands[seat][1]);
        }
    }

    // sample nullopt hands uniformly over the remaining deck
    for (int seat = 0; seat < n_players_; ++seat) {
        if (has_range[seat]) { continue; }
        hands[seat] = sampleUniformHandNoDead(dead);
        markDead(dead, hands[seat][0]);
        markDead(dead, hands[seat][1]);
    }

    sampleCommunityNoDead(dead, community_cards);
}

void CardSampler::sampleRoundCards(vector<Hand>& hands, array<uint8_t, 5>& community_cards) {
    hands.clear();
    hands.resize(static_cast<size_t>(n_players_));

    array<bool, 52> dead_before_hands = frozen_dead_;

    for (int seat = 0; seat < n_players_; ++seat) {
        const optional<Hand>& fixed = frozen_hands_[seat];
        if (fixed) { hands[seat] = *fixed; }
    }

    int restricted_count = 0;
    int only_restricted_seat = -1;
    for (int seat = 0; seat < n_players_; ++seat) {
        if (frozen_hands_[seat]) { continue; }
        if (player_ranges_[seat]) {
            ++restricted_count;
            only_restricted_seat = seat;
        }
    }

    if (restricted_count == 0) {
        sampleRoundCardsUniform(dead_before_hands, hands, community_cards);
        return;
    } else if (restricted_count == 1) {
        sampleRoundCardsOneRangeRestUniform(dead_before_hands, only_restricted_seat, hands, community_cards);
        return;
    } else {
        sampleRoundCardsProductReject(dead_before_hands, hands, community_cards);
    }
}

uint8_t CardSampler::sampleRandomCard(const array<bool, 52>& dead) {
    int live = 0;
    for (uint8_t card = 0; card < 52; ++card) {
        if (!dead[card]) {
            ++live;
        }
    }
    if (live == 0) {
        throw logic_error("CardSampler::sampleRandomCard: no cards left");
    }

    int pick = static_cast<int>(rng_.uniform01() * static_cast<double>(live));
    if (pick >= live) {
        pick = live - 1;
    }

    for (uint8_t card = 0; card < 52; ++card) {
        if (dead[card]) {
            continue;
        }
        if (pick == 0) {
            return card;
        }
        --pick;
    }

    throw runtime_error("CardSampler::sampleRandomCard: internal error");
}
