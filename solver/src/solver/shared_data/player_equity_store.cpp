#include "solver/shared_data/player_equity_store.h"
#include "hand_data/card.h"
#include "ompeval/EquityCalculator.h"

#include <bit>


PlayerEquityStore::PlayerEquityStore(
    const RoundCards& round_cards
) {
    updateCards(round_cards);
}

void PlayerEquityStore::updateCards(
    const RoundCards& round_cards
) {
    stage_to_player_equity_.clear();

    const array<uint8_t, 5>& community_cards = round_cards.getCommunityCards();
    const vector<int>& alive = round_cards.getAlivePlayers();
    const int k = static_cast<int>(alive.size());
    if (k < 2) {
        stage_to_player_equity_[Stage::SHOWDOWN] = stage_to_player_equity_[Stage::RIVER];
        return;
    }

    const uint32_t n_subsets = 1u << k;
    for (Stage stage = Stage::PREFLOP; stage <= Stage::RIVER; stage=Stage(stage + 1)) {
        for (uint32_t sub = 0; sub < n_subsets; ++sub) {
            if (std::popcount(sub) < 2) {
                continue;
            }

            uint64_t player_mask = 0;
            for (int j = 0; j < k; ++j) {
                if (sub & (1u << j)) {
                    player_mask |= 1ULL << alive[j];
                }
            }

            vector<int> indices = playerMaskToIndices(static_cast<uint16_t>(player_mask));
            if (indices.size() < 2) {
                continue;
            }

            bool skip = false;
            for (int player_idx : indices) {
                if (!round_cards.isPlayerAlive(player_idx) || !round_cards.isHandSet(player_idx)) {
                    skip = true;
                    break;
                }
            }
            if (skip) {
                continue;
            }

            vector<Hand> hands_parallel;
            hands_parallel.reserve(indices.size());
            for (int player_idx : indices) {
                hands_parallel.push_back(round_cards.getPlayerHand(player_idx));
            }

            vector<double> equity = calculateEquity(stage, indices, hands_parallel, community_cards);
            stage_to_player_equity_[stage][static_cast<uint16_t>(player_mask)] = equity;
        }
    }

    // just copy river equity to showdown for now
    stage_to_player_equity_[Stage::SHOWDOWN] = stage_to_player_equity_[Stage::RIVER];
}


const vector<double>& PlayerEquityStore::getEquity(
    Stage stage,
    vector<int> players
) const {
    const auto& by_mask = stage_to_player_equity_.at(stage);
    return by_mask.at(indicesToPlayerMask(players));
}


vector<double> PlayerEquityStore::calculateEquity(
    Stage stage,
    const vector<int>& players,
    const vector<Hand>& hands,
    const array<uint8_t, 5>& community_cards
) {
    ompeval::EquityCalculator calculator;
    vector<ompeval::CardRange> ranges;

    // hands[k] corresponds to players[k] (parallel order for ompeval).
    for (size_t i = 0; i < players.size(); ++i) {
        ranges.push_back(
            ompeval::CardRange({hands[i]})
        );
    }

    int n_board_cards = 0;
    switch (stage) {
        case Stage::PREFLOP:
            n_board_cards = 0; break;
        case Stage::FLOP:
            n_board_cards = 3; break;
        case Stage::TURN:
            n_board_cards = 4; break;
        case Stage::RIVER:
            n_board_cards = 5; break;
        default:
            throw runtime_error("Invalid stage");
    }

    uint64_t board_mask = 0;
    for (int i = 0; i < n_board_cards; i++) {
        board_mask |= ompeval::EquityCalculator::cardIdxToBitMask(community_cards[i]);
    }

    bool enumerate_all = true;
    uint64_t dead_cards = 0;
    bool success = calculator.start(ranges, board_mask, dead_cards, enumerate_all);
    if (!success) {
        throw runtime_error("Failed to start equity calculation");
    }
    calculator.wait();
    
    ompeval::EquityCalculator::Results results = calculator.getResults();

    vector<double> equity(results.equity, results.equity + players.size());
    return equity;
}


vector<int> PlayerEquityStore::playerMaskToIndices(uint16_t player_mask) {
    vector<int> indices;
    for (int i = 0; i < 16; i++) {
        if (player_mask & (1 << i)) {
            indices.push_back(i);
        }
    }
    return indices;
}

uint16_t PlayerEquityStore::indicesToPlayerMask(const vector<int>& indices) {
    uint16_t player_mask = 0;
    for (int index : indices) {
        player_mask |= (1 << index);
    }
    return player_mask;
}


