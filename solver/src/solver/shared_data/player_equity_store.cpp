#include "solver/shared_data/player_equity_store.h"
#include "ompeval/EquityCalculator.h"


PlayerEquityStore::PlayerEquityStore(
    const RoundCards& round_cards
) {
    updateCards(round_cards);
}

void PlayerEquityStore::updateCards(
    const RoundCards& round_cards
) {
    const vector<Hand>& hands = round_cards.getPlayerHands();
    const array<uint8_t, 5>& community_cards = round_cards.getCommunityCards();

    uint64_t end_player_mask = 1 << hands.size();

    for (Stage stage = Stage::PREFLOP; stage <= Stage::RIVER; stage=Stage(stage + 1)) {
        for (uint64_t player_mask = 0; player_mask < end_player_mask; player_mask++) {
            vector<int> indices = playerMaskToIndices(player_mask);
            if (indices.size() < 2) { continue; }

            vector<double> equity = calculateEquity(stage, indices, hands, community_cards);
            stage_to_player_equity_[stage][player_mask] = equity;
        }
    }

    // just copy river equity to showdown for now
    stage_to_player_equity_[Stage::SHOWDOWN] = stage_to_player_equity_[Stage::RIVER];
}


const vector<double>& PlayerEquityStore::getEquity(
    Stage stage,
    vector<int> players
) const {
    return stage_to_player_equity_.at(stage).at(indicesToPlayerMask(players));
}


vector<double> PlayerEquityStore::calculateEquity(
    Stage stage,
    const vector<int>& players,
    const vector<Hand>& hands,
    const array<uint8_t, 5>& community_cards
) {
    ompeval::EquityCalculator calculator;
    vector<ompeval::CardRange> ranges;

    for (int player : players) {
        ranges.push_back(
            ompeval::CardRange({hands[player]})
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


