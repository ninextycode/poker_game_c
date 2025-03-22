#include "game_model/hand_data/HandData.h"
#include <assert.h>
#include <stdexcept>


HandData::HandData(
    vector<int> player_stacks,
    int small_blind, int big_blind
):
    stage(PREFLOP),
    n_players(player_stacks.size()),
    n_players_not_folded(player_stacks.size()),
    small_blind(small_blind),
    big_blind(big_blind),
    player_stacks(player_stacks),
    player_folded(player_stacks.size(), false),
    player_allin(player_stacks.size(), false),
    winning_pots(),
    hand_ranks(player_stacks.size()),
    action_turn_tracker(this),
    bet_validator(this),
    bet_collector(this),
    game_cards(this)
{
    for (int stack : player_stacks) {
        if (stack <= 0) {
            throw std::invalid_argument("Player stack must be positive");
        }
    }

    for (int i = 0; i < n_players; i++) {
        hand_ranks[i] = -1;
    }
}

HandData::~HandData() {}


Stage HandData::getCurrentStage() {
    return stage;
}

int HandData::getValueToCall() {
    return bet_validator.getValueToCall();
}

int HandData::getMinRaise() {
    return bet_validator.getMinRaise();
}

bool HandData::canBet(int player_idx) {
    return action_turn_tracker.canBet(player_idx);
}

void HandData::postBlinds() {
    postSmallBlind();
    postBigBlind();
}

BetResult HandData::postSmallBlind() {
    int stack = player_stacks[getCurrentPlayerIdx()];
    int bet = min(stack, small_blind);
    BetResult result = collectBet(bet);
    return result;
}

BetResult HandData::postBigBlind() {
    int stack = player_stacks[getCurrentPlayerIdx()];
    int bet = min(stack, big_blind);
    BetResult result = collectBet(bet);
    return result;
}

void HandData::advanceToFlop(int card1, int card2, int card3) {
    game_cards.setFlop(card1, card2, card3);
    advanceToNextStage();
}

void HandData::advanceToTurn(int card) {
    game_cards.setTurn(card);
    advanceToNextStage();
}

void HandData::advanceToRiver(int card) {
    game_cards.setRiver(card);
    advanceToNextStage();
}

void HandData::advanceToShowdown() {
    advanceToNextStage();
}


int HandData::getCurrentPlayerIdx() {
    return action_turn_tracker.getCurrentPlayerIdx();
}

BetResult HandData::collectBet(int amount) {
    BetResult result;
    result.bet_type = WRONG_STATE;
    result.bet_amount = -1;
    result.new_stack = -1;

    if (stage == SHOWDOWN || n_players_not_folded == 1) {
        return result;
    }

    int player_idx = getCurrentPlayerIdx();
    if (player_idx < 0 || player_folded[player_idx]) {
        return result;
    }

    if (amount < 0) {
        player_folded[player_idx] = true;
        n_players_not_folded -= 1;
        action_turn_tracker.fold();
        result.bet_type = FOLD;
        result.bet_amount = 0;
        result.new_stack = player_stacks[player_idx];
        return result;
    }

    bool allin = (amount == player_stacks[player_idx]);
    int to_call = getValueToCall();
    bool raise = (amount > to_call);

    bool small_blind = bet_validator.needSmallBlind();
    bool big_blind = bet_validator.needBigBlind();

    bool success = bet_validator.collectBet(amount, allin);
    if (!success) {
        result.bet_type = WRONG_VALUE;
        result.new_stack = player_stacks[player_idx];
        return result;
    }
    
    bet_collector.collectBet(player_idx, amount);
    player_stacks[player_idx] -= amount;

    result.new_stack = player_stacks[player_idx];
    result.bet_amount = amount;

    if (allin) {
        player_allin[player_idx] = true;
        if (raise) {
            action_turn_tracker.allinRaise();
            result.bet_type = ALLIN_RAISE;
        } else {
            action_turn_tracker.allinCall();
            result.bet_type = ALLIN_CALL;
        }
    } else {
        if (raise) {
            action_turn_tracker.betOrRaise();
            result.bet_type = RAISE;
        } else {
            action_turn_tracker.checkOrCall();
            result.bet_type = (amount == 0) ? CHECK : CALL;
        }
    }

    if (small_blind) {
        result.bet_type = SMALL_BLIND;
    } else if (big_blind) {
        result.bet_type = BIG_BLIND;
    }

    return result;
}

void HandData::advanceToNextStage() {
    action_turn_tracker.advanceToNextStage();
    bet_collector.advanceToNextStage();
    bet_validator.advanceToNextStage();
    stage = (Stage) (stage + 1);
}

int HandData::getCurrentStageBet(int player_idx) {
    return bet_collector.getCurrentStageBet(player_idx);
}

Hand HandData::getPlayerHand(int player_idx) {
    return game_cards.getPlayerHand(player_idx);
}

int HandData::getPlayerStack(int player_idx) {
    return player_stacks[player_idx];
}

vector<int> HandData::getCommunityCards() {
    return game_cards.getCommunityCards();
}

array<int, 3> HandData::getFlop() {
    return game_cards.getFlop();
}

int HandData::getTurn() {
    return game_cards.getTurn();
}

int HandData::getRiver() {
    return game_cards.getRiver();
}

void HandData::dealPlayerHands(const vector<Hand>& hands) {
    for (size_t i = 0; i < hands.size(); i++) {
        game_cards.setPlayerHand(i, hands[i]);
    }
}

void HandData::dealPlayerHands(int player_idx, const Hand& hand) {
    game_cards.setPlayerHand(player_idx, hand);
}

vector<Pot> HandData::getTotalPots() {
    return bet_collector.getTotalPots();
}

vector<Pot> HandData::getPotsBeforeCurrentStage() {
    return bet_collector.getPotsBeforeCurrentStage();
}

bool HandData::handFinished() {
    return (
        this->stage == SHOWDOWN || 
        this->n_players_not_folded == 1
    );
}

void HandData::calculateWinnings() {
    this->hand_ranks = game_cards.getHandRanks();
    this->winning_pots = bet_collector.getWinningsPots(
        this->hand_ranks
    );

    vector<int> winnings = BetCollector::winningsPotsToWinnings(
        n_players, winning_pots
    );
    for (int i = 0; i < n_players; i++) {
        player_stacks[i] += winnings[i];
    }
}

vector<int> HandData::getFinalPlayerStacks() {
    return player_stacks;
}

vector<Pot> HandData::getWinningsPots() {
    return winning_pots;
}

vector<int> HandData::getHandRanks() {
    return hand_ranks;
}