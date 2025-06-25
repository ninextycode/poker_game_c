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
    players(),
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

    // Initialize players with their initial stacks
    for (int stack : player_stacks) {
        players.emplace_back(stack);
    }

    for (int i = 0; i < n_players; i++) {
        hand_ranks[i] = -1;
    }
}

HandData::HandData(const HandData& other)
:
    stage(other.stage),
    n_players(other.n_players),
    n_players_not_folded(other.n_players_not_folded),
    small_blind(other.small_blind),
    big_blind(other.big_blind),
    players(other.players),
    winning_pots(other.winning_pots),
    hand_ranks(other.hand_ranks),
    action_turn_tracker(other.action_turn_tracker),  // Copy the entire object
    bet_validator(other.bet_validator),              // Copy the entire object
    bet_collector(other.bet_collector),              // Copy the entire object
    game_cards(other.game_cards)                     // Copy the entire object
{
    // Update the HandData pointer in all copied helper classes to point to this new instance
    action_turn_tracker.hand_data = this;
    bet_validator.hand_data = this;
    bet_collector.hand_data = this;
    game_cards.hand_data = this;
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
    int stack = players[getCurrentPlayerIdx()].stack;
    int bet = min(stack, small_blind);
    BetResult result = collectBet(bet);
    return result;
}

BetResult HandData::postBigBlind() {
    int stack = players[getCurrentPlayerIdx()].stack;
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
        result.new_stack = players[player_idx].stack;
        return result;

    } else if (bet_type == FOLD) {
        players[player_idx].folded = true;
        players[player_idx].hand = {-1, -1}; // Clear hand when folded
        n_players_not_folded -= 1;

        action_turn_tracker.fold();
        
        result.current_bet = 0;
        result.total_stage_bet = getCurrentStageBet(player_idx);
        result.new_stack = players[player_idx].stack;
        return result;

    } else {
        players[player_idx].stack -= amount;
        
        if (
            bet_type == SMALL_BLIND_ALLIN ||
            bet_type == BIG_BLIND_ALLIN ||
            bet_type == ALLIN_CALL || 
            bet_type == ALLIN_BET ||
            bet_type == ALLIN_RAISE
        ) {
            players[player_idx].allin = true;
        }

        // Update bet values
        bet_collector.collectBet(player_idx, amount);
        // now getCurrentStageBet and player_stack contain updated values

        result.current_bet = amount;
        result.total_stage_bet = getCurrentStageBet(player_idx);
        result.new_stack = players[player_idx].stack;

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
            throw runtime_error("Invalid bet type");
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
    return players[player_idx].hand;
}

int HandData::getPlayerStack(int player_idx) {
    return players[player_idx].stack;
}


bool HandData::stageFinished() {
    return getCurrentPlayerIdx() == -1;
}

const vector<int>& HandData::getCommunityCards() const {
    return game_cards.getCommunityCards();
}

const vector<Hand>& HandData::getHands() const {
    // Since we can't return a reference to a temporary, we'll need to change the interface
    // For now, let's use game_cards but we should consider refactoring this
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
        players[i].hand = hands[i];
    }
}

void HandData::dealPlayerHands(int player_idx, const Hand& hand) {
    players[player_idx].hand = hand;
}

vector<Pot> HandData::getPots() {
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
            if (!players[i].folded) {
                hand_ranks[i] = 0;
                break;
            }
        }
    } else {
        throw logic_error("Hand has not finished");
    }

    this->winning_pots = bet_collector.getWinningsPots(
        this->hand_ranks
    );

    vector<int> winnings = BetCollector::winningsPotsToWinnings(
        n_players, winning_pots
    );
    for (int i = 0; i < n_players; i++) {
        players[i].stack += winnings[i];
    }
}

vector<int> HandData::getFinalPlayerStacks() {
    vector<int> stacks;
    for (const auto& player : players) {
        stacks.push_back(player.stack);
    }
    return stacks;
}

vector<Pot> HandData::getWinningsPots() {
    return winning_pots;
}

vector<int> HandData::getHandRanks() {
    return hand_ranks;
}
		
vector<PotEquity> HandData::getPotsEquity() {
    vector<Pot> pots = getPots();
    vector<PotEquity> pot_equities;

    for (Pot& pot : pots) {
        vector<double> equity = game_cards.getEquity(pot.players);
        pot_equities.push_back(
            PotEquity{
                std::move(pot), std::move(equity)
            }
        );
    }

    return pot_equities;
}


vector<double> HandData::getEV() {
    vector<double> ev(n_players, 0);
    vector<PotEquity> pot_equity = getPotsEquity();
    for (const PotEquity& pe : pot_equity) {
        for (size_t i = 0; i < pe.equity.size(); i++) {
            ev[i] += pe.equity[i] * pe.pot.amount;
        }
    }
    return ev;
}