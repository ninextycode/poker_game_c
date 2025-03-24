#include "game_model/hand_data/HandData.h"
#include <assert.h>
#include <stdexcept>

HandData::HandData(
    const vector<int>& player_stacks,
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

    BetType bet_type = bet_validator.collectBet(amount);
    result.bet_type = bet_type;

    int player_idx = this->getCurrentPlayerIdx();
    
    if (bet_type == WRONG_STATE) {
        result.current_bet = -1;
        result.total_stage_bet = -1;
        result.new_stack = -1;    
        return result;

    } else  if (bet_type == WRONG_VALUE) {
        result.current_bet = -1;
        result.total_stage_bet = getCurrentStageBet(player_idx);
        result.new_stack = player_stacks[player_idx];
        return result;

    } else if (bet_type == FOLD) {
        player_folded[player_idx] = true;
        game_cards.foldPlayerHand(player_idx);
        n_players_not_folded -= 1;

        action_turn_tracker.fold();
        
        result.current_bet = 0;
        result.total_stage_bet = getCurrentStageBet(player_idx);
        result.new_stack = player_stacks[player_idx];
        return result;

    } else {
        player_stacks[player_idx] -= amount;
        
        if (
            bet_type == SMALL_BLIND_ALLIN ||
            bet_type == BIG_BLIND_ALLIN ||
            bet_type == ALLIN_CALL || 
            bet_type == ALLIN_BET ||
            bet_type == ALLIN_RAISE
        ) {
            player_allin[player_idx] = true;
        }

        // Update bet values
        bet_collector.collectBet(player_idx, amount);
        // now getCurrentStageBet and player_stack contain updated values

        result.current_bet = amount;
        result.total_stage_bet = getCurrentStageBet(player_idx);
        result.new_stack = player_stacks[player_idx];

        switch (bet_type) {
        case SMALL_BLIND:
        case SMALL_BLIND_ALLIN:
            action_turn_tracker.smallBlind();
            break;
        case BIG_BLIND:
        case BIG_BLIND_ALLIN:
            action_turn_tracker.bigBlind();
            break;
        case CHECK:
        case CALL:
        case ALLIN_CALL:
            action_turn_tracker.checkOrCall();
            break;
        case BET:
        case RAISE:
        case ALLIN_BET:
        case ALLIN_RAISE:
            action_turn_tracker.betOrRaise();
            break;
        default:
            throw std::runtime_error("Invalid bet type");
        }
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

const vector<int>& HandData::getCommunityCards() const {
    return game_cards.getCommunityCards();
}

const vector<Hand>& HandData::getHands() const {
    return game_cards.getHands();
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
    if (stage == SHOWDOWN) {
        this->hand_ranks = game_cards.getHandRanks();
    } else if (n_players_not_folded == 1) {
        this->hand_ranks = vector<int>(n_players, -1);
        for (int i = 0; i < n_players; i++) {
            if (!player_folded[i]) {
                hand_ranks[i] = 0;
                break;
            }
        }
    } else {
        throw std::runtime_error("Hand is not finished");
    }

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