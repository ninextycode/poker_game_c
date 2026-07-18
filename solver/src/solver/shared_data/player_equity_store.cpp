#include "solver/shared_data/player_equity_store.h"
#include "solver/round_cards/equity_calc.h"

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <utility>

using namespace std;


PlayerEquityStore::PlayerEquityStore(
    Stage first_stage,
    Stage last_stage
) : 
    first_equity_stage_(first_stage),
    last_equity_stage_(last_stage) 
{}

void PlayerEquityStore::setFirstEquityStage(Stage s) {
    first_equity_stage_ = s;
}

void PlayerEquityStore::setLastEquityStage(Stage s) {
    last_equity_stage_ = s;
}

void PlayerEquityStore::updateCards(const RoundCards& round_cards) {
    const LivePlayersIdx& alive = round_cards.alivePlayersIdx();
    for (size_t alive_i = 0; alive_i < alive.nAlive(); ++alive_i) {
        int p = alive.sIdx(alive_i);
        if (!round_cards.isHandSet(p)) {
            throw invalid_argument(
                "PlayerEquityStore::updateCards: alive player has no hole cards set"
            );
        }
    }

    vector<Hand> hands_by_player_index;
    for (int p = 0; p < alive.nPlayers(); ++p) {
        if (alive.isAlive(p)) {
            hands_by_player_index.push_back(round_cards.getPlayerHand(p));
        } else {
            hands_by_player_index.push_back(EMPTY_HAND);
        }
    }
    
    vector<uint8_t> community_cards = round_cards.getCommunityCards();
    updateCards(hands_by_player_index, community_cards);
}


void PlayerEquityStore::updateCards(
    const vector<Hand>& hands_by_player_index,
    const vector<uint8_t>& community_cards
) {
    stage_to_player_equity_.clear();

    size_t n_players = hands_by_player_index.size();
    if (n_players >= 16) {
        throw invalid_argument(
            "PlayerEquityStore::updateCards: at most 15 table seats supported for equity masks"
        );
    }

    const uint16_t mask_limit = uint16_t(1u << n_players);

    using clock = chrono::steady_clock;
    int total_equity_calls = 0;
    clock::time_point total_t0{};
    if (log_equity_phases_) {
        total_t0 = clock::now();
    }

    const EquityCalc& equity_calc = EquityCalc::instance();

    for (Stage stage = first_equity_stage_; stage <= last_equity_stage_; stage = Stage(stage + 1)) {
        int street_equity_calls = 0;
        clock::time_point street_t0{};
        if (log_equity_phases_) {
            street_t0 = clock::now();
        }

        const vector<uint8_t> board(community_cards.begin(), community_cards.begin() + nCardsOnStage(stage));

        for (uint16_t player_mask = 0; player_mask < mask_limit; ++player_mask) {
            vector<int> indices = playerMaskToIndices(player_mask);
            if (indices.size() < 2) {
                continue;
            }

            bool skip = false;
            // we keep player equity according to the indices of the RoundCards object
            // for the dead players, we just skip evaluation, but the indices are taking dead players into account
            // so for the case of player 1 and 5 being alive, we get their equities 
            // by the indices of 1 and 5, not 0 and 1

            for (int p : indices) {
                if (hands_by_player_index[p] == EMPTY_HAND) {
                    skip = true;
                    break;
                }
            }
            if (skip) {
                continue;
            }

            vector<Hand> game_state_hands;
            game_state_hands.reserve(indices.size());
            for (int p : indices) {
                game_state_hands.push_back(hands_by_player_index[p]);
            }

            vector<double> game_state_equity_vec = equity_calc.calculateEquity(game_state_hands, span(board));
            stage_to_player_equity_[stage][player_mask] = std::move(game_state_equity_vec);
            ++street_equity_calls;
        }

        total_equity_calls += street_equity_calls;

        if (log_equity_phases_) {
            const double street_ms = chrono::duration<double, milli>(clock::now() - street_t0).count();
            cerr << "[PlayerEquityStore] updateCards street=" << to_string(stage)
                 << " equity_computations=" << street_equity_calls
                 << " time_ms=" << street_ms << '\n';
        }
    }

    if (log_equity_phases_) {
        const double total_ms = chrono::duration<double, milli>(clock::now() - total_t0).count();
        cerr << "[PlayerEquityStore] updateCards total equity_computations=" << total_equity_calls
             << " total_time_ms=" << total_ms << '\n';
    }

    stage_to_player_equity_[Stage::SHOWDOWN] = stage_to_player_equity_[Stage::RIVER];
}


const vector<double>& PlayerEquityStore::getEquity(
    Stage stage,
    vector<int> players
) const {
    const auto& equity_on_stage_by_mask = stage_to_player_equity_.at(stage);
    return equity_on_stage_by_mask.at(indicesToPlayerMask(players));
}


vector<int> PlayerEquityStore::playerMaskToIndices(uint16_t player_mask) {
    vector<int> indices;
    for (int i = 0; i < 16; i++) {
        if (player_mask & (1u << i)) {
            indices.push_back(i);
        }
    }
    return indices;
}

uint16_t PlayerEquityStore::indicesToPlayerMask(const vector<int>& indices) {
    uint16_t player_mask = 0;
    for (int index : indices) {
        player_mask |= (1u << index);
    }
    return player_mask;
}
