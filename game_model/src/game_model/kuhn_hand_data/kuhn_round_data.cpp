#include "game_model/kuhn_hand_data/kuhn_round_data.h"
#include <stdexcept>

KuhnRoundData::KuhnRoundData()
    : pot_(0), 
    curent_player_(-1),
    player_stacks_({2, 2}),
    player_cards_({-1, -1}),
    common_card_(-1),
    bet_to_match_(-1),
    betting_history_(),
    showdown_(false),
    finished_(false)
{}

// Returns the current player to act
int KuhnRoundData::getCurrentPlayer() const {
    return curent_player_;
}

int KuhnRoundData::getCurrentBetToMatch() const {
    return bet_to_match_;
}

int KuhnRoundData::getCurrentPlayerCard() const {
    return player_cards_[curent_player_];
}

int KuhnRoundData::getPlayerCard(int player_idx) const {
    return player_cards_[player_idx];
}

// Posts blinds (antes) for both players and sets up the round
void KuhnRoundData::postBlinds() {
    player_stacks_[0] -= 1;
    player_stacks_[1] -= 1;
    pot_ = 2;
    curent_player_ = 0;
    bet_to_match_ = -1;  // no bet to match yet
}

// Deal a card to a player (0 or 1)
void KuhnRoundData::dealPlayerCard(int player_idx, int card) {
    player_cards_[player_idx] = card;
}

bool KuhnRoundData::allCardsDealt() const {
    return isCardDealt(0) && isCardDealt(1);
}

bool KuhnRoundData::isCardDealt(int player_idx) const {
    return player_cards_[player_idx] != -1;
}

// Player makes a bet (1 = bet, 0 = check/call, -1 = fold)
void KuhnRoundData::makeBet(int action) {
    betting_history_.push_back(action);

    if (action == -1) {
        // Fold: other player wins the pot
        finished_ = true;
        int winner = 1 - curent_player_;
        player_stacks_[winner] += pot_;
        pot_ = 0;

    } else if (action == 0) {
        // Check
        if (bet_to_match_ == -1) {
            // first check
            bet_to_match_ = 0;
        } else {
            // second check - showdown
            showdownAllocateWinnings();
            finished_ = true;
        }

    } else if (action == 1) {
        pot_ += 1;
        player_stacks_[curent_player_] -= 1;

        // Bet or Call
        if (bet_to_match_ == -1 || bet_to_match_ == 0) {
            // first bet
            bet_to_match_ = 1;
        } else {
            // call - showdown
            showdownAllocateWinnings();
            finished_ = true;
        }
    }    
        
    curent_player_ = 1 - curent_player_;
}


void KuhnRoundData::showdownAllocateWinnings() {    
    int player_0_combo = player_cards_[0];
    int player_1_combo = player_cards_[1];
    
    // Compare combinations and allocate winnings
    if (player_0_combo > player_1_combo) {
        player_stacks_[0] += pot_;
    } else if (player_0_combo < player_1_combo) {
        player_stacks_[1] += pot_;
    } else {
        player_stacks_[0] += pot_ / 2;
        player_stacks_[1] += pot_ / 2;
    }
    
    pot_ = 0;
    showdown_ = true;
}

// Returns true if the round is finished
bool KuhnRoundData::roundFinished() const {
    return finished_;
}

// Returns the final stacks after the round is finished
const array<int, 2>& KuhnRoundData::getFinalStacks() const {
    return player_stacks_;
}

// Returns the betting history
const vector<int>& KuhnRoundData::getBettingHistory() const {
    return betting_history_;
}

