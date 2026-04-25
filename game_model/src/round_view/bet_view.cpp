#include "round_view/bet_view.h"
#include "hand_data/bet_type.h"
#include <algorithm>
#include <cassert>
#include <limits>


BetView::BetView(RoundData& round_data)
    : AbstractRoundDataView(round_data) {
}

bool BetView::onlyCallOrFold() const {
    return data_ref().only_call_possible_;
}

BetType BetView::decideBetType(int player_idx, int increment) const {
    if (data_ref().stage_ == SHOWDOWN || data_ref().n_players_not_folded_ == 1) {
        return WRONG_STATE;
    }

    if (player_idx < 0 || data_ref().players_data_.folded[player_idx]) {
        return WRONG_STATE;
    }

    if (increment > data_ref().players_data_.stack[player_idx]) {
        return WRONG_VALUE;
    }

    if (increment < 0) {
        if (increment == -1) {
            return FOLD;
        } else {
            return WRONG_VALUE;
        }
    }

    int potential_total_round_bet = getPlayerBetChipsCurrentStage(player_idx) + increment;
    bool is_allin = increment == data_ref().players_data_.stack[player_idx];
    bool is_check_or_call = potential_total_round_bet <= data_ref().to_call_;

    if (!is_check_or_call && onlyCallOrFold()) {
        return WRONG_VALUE;
    }

    bool is_first_bet_of_this_stage = data_ref().to_call_ == 0 && increment > 0;

    bool valid_value = validateBetValue(potential_total_round_bet, is_allin);
    if (!valid_value) {
        return WRONG_VALUE;
    }

    if (is_allin) {
        if (data_ref().need_small_blind_) {
            return SMALL_BLIND_ALLIN;
        } else if (data_ref().need_big_blind_) {
            return BIG_BLIND_ALLIN;
        } else if (is_check_or_call) {
            return ALLIN_CALL;
        } else if (is_first_bet_of_this_stage) {
            return ALLIN_BET;
        } else {
            return ALLIN_RAISE;
        }

    } else {

        if (data_ref().need_small_blind_) {
            return SMALL_BLIND;
        } else if (data_ref().need_big_blind_) {
            return BIG_BLIND;
        } else if (is_check_or_call) {
            return (increment == 0) ? CHECK : CALL;
        } else if (is_first_bet_of_this_stage) {
            return BET;
        } else {
            return RAISE;
        }
    }
}

void BetView::collectBet(int player_idx, int increment, BetType bet_type) {
    // process the bet effect on the stacks and the round betting
    // needs to be called before turn_order_view_ processes the bet
    
    assert(bet_type != WRONG_STATE && bet_type != WRONG_VALUE);

    if (data_ref().need_small_blind_) {
        assert(bet_type == SMALL_BLIND || bet_type == SMALL_BLIND_ALLIN);
        data_ref().need_small_blind_ = false;
    } else if (data_ref().need_big_blind_) {
        assert(bet_type == BIG_BLIND || bet_type == BIG_BLIND_ALLIN);
        data_ref().need_big_blind_ = false;
    }

    data_ref().current_round_player_bets_[player_idx] += increment;
    data_ref().total_player_bets_[player_idx] += increment;
    data_ref().players_data_.stack[player_idx] -= increment;

    bool is_allin_not_blind = \
        bet_type == ALLIN_CALL ||
        bet_type == ALLIN_BET ||
        bet_type == ALLIN_RAISE;
    
    bool is_allin = \
        is_allin_not_blind ||
        bet_type == SMALL_BLIND_ALLIN ||
        bet_type == BIG_BLIND_ALLIN;

    bool is_proper_raise = getTotalPlayerBetChips(player_idx) >= getMinRaiseToChips();
    data_ref().players_data_.allin[player_idx] = is_allin;

    if (is_allin_not_blind && !is_proper_raise) {
        // short stack allin - the player who was to end the round is now the last possible raiser
        if (data_ref().last_possible_raiser_idx_ == -1) {
            // if last_possible_raiser_idx_ not -1 it means that another short stack was already allin
            // if another short stack was already allin, keep the state as is
            // second allin does not reopen betting and does not change the last possible raiser
            data_ref().last_possible_raiser_idx_ = data_ref().end_player_idx_;
        }
    }

    if (player_idx == data_ref().last_possible_raiser_idx_) {
        data_ref().only_call_possible_ = true;
    }

    updateExpectedBetValues(data_ref().current_round_player_bets_[player_idx]);

    if (bet_type == FOLD) {
        updateEffectiveAllInBetSize();
    }
}

void BetView::advanceToNextStage() {
    for (int i = 0; i < data_ref().n_players_; i++) {
        data_ref().prev_rounds_player_bets_[i] += data_ref().current_round_player_bets_[i];
        data_ref().current_round_player_bets_[i] = 0;
    }
    data_ref().to_call_ = 0;
    data_ref().min_raise_to_ = data_ref().big_blind_;
    data_ref().only_call_possible_ = false;
    data_ref().last_possible_raiser_idx_ = -1;
}

int BetView::getValueToCallChips() const {
    return data_ref().to_call_;
}

int BetView::getMinRaiseToChips() const {
    if (onlyCallOrFold()) { return -1; }
    return data_ref().min_raise_to_;
}

bool BetView::needSmallBlind() const {
    return data_ref().need_small_blind_;
}

bool BetView::needBigBlind() const {
    return data_ref().need_big_blind_;
}

int BetView::getPreviousRoundsPlayerBetChips(int player_idx) const {
    return data_ref().prev_rounds_player_bets_[player_idx];
}

int BetView::getPlayerBetChipsCurrentStage(int player_idx) const {
    return data_ref().current_round_player_bets_[player_idx];
}

const vector<int>& BetView::getPlayerBetsChipsCurrentStage() const {
    return data_ref().current_round_player_bets_;
}

int BetView::getTotalPlayerBetChips(int player_idx) const {
    return data_ref().total_player_bets_[player_idx];
}

const vector<int>& BetView::getPlayerBetsChipsTotal() const {
    return data_ref().total_player_bets_;
}

int BetView::getTotalPotChips() const {
    int total_pot = 0;
    for (int player_bet : data_ref().total_player_bets_) {
        total_pot += player_bet;
    }
    return total_pot;
}

vector<Pot<>> BetView::getPotsChips() const {
    return buildPotsChips(data_ref().total_player_bets_);
}

vector<Pot<>> BetView::getPotsChipsBeforeCurrentStage() const {
    return buildPotsChips(data_ref().prev_rounds_player_bets_);
}

vector<Pot<>> BetView::getWinningsPotsChips(
    const vector<int>& hand_ranks
) const {
    vector<Pot<>> pots = getPotsChips();
    vector<Pot<>> winnings_pots;

    for (size_t i = 0; i < pots.size(); i++) {
        Pot<> winnings_pot;
        winnings_pot.amount = pots[i].amount;
        int best_rank = numeric_limits<int>::min();
        for (int player_idx : pots[i].players) {
            if (data_ref().players_data_.folded[player_idx]) {
                continue;
            }
            if (hand_ranks[player_idx] > best_rank) {
                best_rank = hand_ranks[player_idx];
                winnings_pot.players = {player_idx};
            } else if (hand_ranks[player_idx] == best_rank) {
                winnings_pot.players.push_back(player_idx);
            }
        }
        winnings_pots.push_back(winnings_pot);
    }

    // last pot may include uncalled amount
    
    return winnings_pots;
}

vector<int> BetView::winningsPotsToWinnings(
    int n_players, const vector<Pot<>>& winnings_pots
) {
    vector<int> wins(n_players, 0);

    for (size_t i = 0; i < winnings_pots.size(); i++) {
        const Pot<>& pot = winnings_pots[i];
        int winner_count = pot.players.size();
        int share = pot.amount / winner_count;
        int share_remainder = pot.amount % winner_count;
        for (int player_idx : pot.players) {
            wins[player_idx] += share;
            if (share_remainder > 0) {
                wins[player_idx] += 1;
                share_remainder -= 1;
            }
        }
    }

    return wins;
}

bool BetView::validateBetValue(int total_round_bet, bool is_allin) const {
    if (data_ref().need_small_blind_) {
        if (!(total_round_bet == data_ref().small_blind_ || is_allin)) {
            return false;
        }

    } else if (data_ref().need_big_blind_) {
        if (!(total_round_bet == data_ref().big_blind_ || is_allin)) {
            return false;
        }

    } else if (!is_allin) {
        if (total_round_bet < data_ref().to_call_) {
            return false;
        } else if (
            total_round_bet > data_ref().to_call_ &&
            total_round_bet < data_ref().min_raise_to_
        ) {
            return false;
        }
    }

    return true;
}

void BetView::updateExpectedBetValues(int new_player_total_round_bet) {
    if (new_player_total_round_bet > data_ref().to_call_) {
        int effective_raise_by = new_player_total_round_bet - data_ref().to_call_;
        int min_raise_by = data_ref().min_raise_to_ - data_ref().to_call_;

        data_ref().min_raise_to_ =
            new_player_total_round_bet + max(effective_raise_by, min_raise_by);
        data_ref().to_call_ = new_player_total_round_bet;
    }
}

void BetView::updateEffectiveAllInBetSize() {
    // find the 2nd largest initial stack size that is not folded
    int max1 = data_ref().players_data_.initial_stack[0];
    int max2 = data_ref().players_data_.initial_stack[1];
    if (max2 > max1) { std::swap(max1, max2); }
    
    for (size_t i = 2; i < data_ref().players_data_.initial_stack.size(); i++) {
        if (data_ref().players_data_.folded[i]) { continue; }
        int x = data_ref().players_data_.initial_stack[i];
        if (x >= max1) {
            max2 = max1;
            max1 = x;
        } else if (x > max2) {
            max2 = x;
        }
    }

    data_ref().effective_allin_total_bet_size_ = max2;
}

int BetView::getEffectiveAllInTotalBetSizeChips() const {
    return data_ref().effective_allin_total_bet_size_;
}

int BetView::getCurrentPlayerEffectiveStackChips() const {
    int total_bet_to_allin = getEffectiveAllInTotalBetSizeChips();
    int total_player_bet = getTotalPlayerBetChips(data_ref().current_player_idx_);
    int bet_to_allin = total_bet_to_allin - total_player_bet;
    int player_stack = data_ref().players_data_.stack[data_ref().current_player_idx_];
    return min(player_stack, bet_to_allin);
}

bool BetView::allActivePlayersAreAllin() const {
    const int& effective_allin = data_ref().effective_allin_total_bet_size_;
    for (int i = 0; i < data_ref().n_players_; i++) {
        if (data_ref().players_data_.folded[i]) {
            continue;
        }
        if (data_ref().total_player_bets_[i] < effective_allin) {
            return false;
        }
    }
    return true;
}

int BetView::getCutoffBetChips(const vector<int>& bets) const {
    // to correctly curoff the amount that is returned uncalled, 
    // in case when only one player is left in the pot we set cutoff 
    // to the largest amount out of the players who folded
    int n_players_with_bets_not_folded = 0;
    int n_players_with_bets = 0;
    int max_folded_bet = 0;

    // otherwise, we use the minimum bet among the players who did not fold
    int cutoff_bet = -1;
    for (size_t i = 0; i < bets.size(); i++) {
        if (data_ref().players_data_.folded[i]) {
            max_folded_bet = max(max_folded_bet, bets[i]);
        }

        if (bets[i] > 0) {
            n_players_with_bets++;
            if(!data_ref().players_data_.folded[i]) {    
                n_players_with_bets_not_folded++;
                cutoff_bet = cutoff_bet < 0 ? bets[i] : min(cutoff_bet, bets[i]);
            }
        }
    }
    
    if (n_players_with_bets > 1 && n_players_with_bets_not_folded == 1) {
        return max_folded_bet;
    } else {
        return cutoff_bet;
    }
}

vector<Pot<>> BetView::buildPotsChips(vector<int> bets) const {
    vector<Pot<>> pots;

    int cutoff_bet = getCutoffBetChips(bets);

    while (cutoff_bet > 0) {
        Pot<> pot;
        for (size_t i = 0; i < bets.size(); i++) {
            if (bets[i] > 0) {
                int value = min(bets[i], cutoff_bet);
                pot.amount += value;
                bets[i] -= value;
                if (!data_ref().players_data_.folded[i]) {
                    pot.players.push_back(i);
                }
            }
        }
        pots.push_back(pot);
        cutoff_bet = getCutoffBetChips(bets);
    }

    return pots;
}
