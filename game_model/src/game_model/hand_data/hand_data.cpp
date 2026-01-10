#include "game_model/hand_data/hand_data.h"
#include <assert.h>
#include <stdexcept>

HandData::HandData(
    const vector<int>& player_stacks,
    int small_blind, int big_blind
):
    stage_(PREFLOP),
    n_players_(player_stacks.size()),
    n_players_not_folded_(player_stacks.size()),
    small_blind_(small_blind),
    big_blind_(big_blind),
    players_(),
    winning_pots_(),
    hand_ranks_(player_stacks.size()),
    action_turn_tracker_(this),
    bet_validator_(this),
    bet_collector_(this),
    game_cards_(this)
{
    for (int stack : player_stacks) {
        if (stack <= 0) {
            throw std::invalid_argument("Player stack must be positive");
        }
    }

    // Initialize players with their initial stacks
    for (int stack : player_stacks) {
        players_.emplace_back(stack);
    }

    for (int i = 0; i < n_players_; i++) {
        hand_ranks_[i] = -1;
    }
}

HandData::HandData(const HandData& other)
:
    stage_(other.stage_),
    n_players_(other.n_players_),
    n_players_not_folded_(other.n_players_not_folded_),
    small_blind_(other.small_blind_),
    big_blind_(other.big_blind_),
    players_(other.players_),
    winning_pots_(other.winning_pots_),
    hand_ranks_(other.hand_ranks_),
    action_turn_tracker_(other.action_turn_tracker_),  // Copy the entire object
    bet_validator_(other.bet_validator_),              // Copy the entire object
    bet_collector_(other.bet_collector_),              // Copy the entire object
    game_cards_(other.game_cards_)                     // Copy the entire object
{
    // Update the HandData pointer in all copied helper classes to point to this new instance
    action_turn_tracker_.hand_data_ = this;
    bet_validator_.hand_data_ = this;
    bet_collector_.hand_data_ = this;
    game_cards_.hand_data_ = this;
}

HandData::~HandData() {}

int HandData::getCurrentPlayerStack() const {
    return getPlayerStack(getCurrentPlayerIdx());
}

int HandData::getBigBlindValue() const {
    return big_blind_;
}

int HandData::getSmallBlindValue() const {
    return small_blind_;
}

int HandData::getNumberOfPlayers() const {
    return n_players_;
}

Stage HandData::getCurrentStage() const {
    return stage_;
}

int HandData::getValueToCall() const {
    return bet_validator_.getValueToCall();
}

int HandData::getCurrentPlayerValueToCall() const {
    return getValueToCall() - getCurrentPlayerCurrentStageBet();
}

int HandData::getMinRaiseTo() const {
    return bet_validator_.getMinRaiseTo();
}

int HandData::getCurrentPlayerMinRaiseBy() const {
    return getMinRaiseTo() - getCurrentPlayerCurrentStageBet();
}

bool HandData::canBet(int player_idx) {
    return action_turn_tracker_.canBet(player_idx);
}

bool HandData::blindsPosted() const {
    return !(needSmallBlind() || needBigBlind());
}

bool HandData::needSmallBlind() const {
    return bet_validator_.needSmallBlind();
}

bool HandData::needBigBlind() const {
    return bet_validator_.needBigBlind();
}

void HandData::postBlinds() {
    postSmallBlind();
    postBigBlind();
}

BetResult HandData::postSmallBlind() {
    int stack = players_[getCurrentPlayerIdx()].stack;
    int bet = min(stack, small_blind_);
    BetResult result = collectBet(bet);
    return result;
}

BetResult HandData::postBigBlind() {
    int stack = players_[getCurrentPlayerIdx()].stack;
    int bet = min(stack, big_blind_);
    BetResult result = collectBet(bet);
    return result;
}

void HandData::advanceToFlop(int card1, int card2, int card3) {
    game_cards_.setFlop(card1, card2, card3);
    advanceToNextStage();
}

void HandData::advanceToTurn(int card) {
    game_cards_.setTurn(card);
    advanceToNextStage();
}

void HandData::advanceToRiver(int card) {
    game_cards_.setRiver(card);
    advanceToNextStage();
}

void HandData::advanceToShowdown() {
    advanceToNextStage();
}


int HandData::getCurrentPlayerIdx() const {
    return action_turn_tracker_.getCurrentPlayerIdx();
}

BetResult HandData::collectBet(int amount) {
    BetResult result;

    BetType bet_type = bet_validator_.collectBet(amount);
    result.bet_type = bet_type;

    int player_idx = this->getCurrentPlayerIdx();
    
    if (bet_type == WRONG_STATE) {
        result.bet_value = -1;
        result.player_stage_bet = -1;
        result.new_stack = -1;    
        return result;

    } else  if (bet_type == WRONG_VALUE) {
        result.bet_value = -1;
        result.player_stage_bet = getCurrentStageBet(player_idx);
        result.new_stack = players_[player_idx].stack;
        return result;

    } else if (bet_type == FOLD) {
        players_[player_idx].folded = true;
        n_players_not_folded_ -= 1;

        action_turn_tracker_.fold();
        
        result.bet_value = 0;
        result.player_stage_bet = getCurrentStageBet(player_idx);
        result.new_stack = players_[player_idx].stack;
        return result;

    } else {
        players_[player_idx].stack -= amount;
        
        if (
            bet_type == SMALL_BLIND_ALLIN ||
            bet_type == BIG_BLIND_ALLIN ||
            bet_type == ALLIN_CALL || 
            bet_type == ALLIN_BET ||
            bet_type == ALLIN_RAISE
        ) {
            players_[player_idx].allin = true;
        }

        // Update bet values
        bet_collector_.collectBet(player_idx, amount);
        // now getCurrentStageBet and player_stack contain updated values

        result.bet_value = amount;
        result.player_stage_bet = getCurrentStageBet(player_idx);
        result.new_stack = players_[player_idx].stack;

        switch (bet_type) {
        case SMALL_BLIND:
        case SMALL_BLIND_ALLIN:
            action_turn_tracker_.smallBlind();
            break;
        case BIG_BLIND:
        case BIG_BLIND_ALLIN:
            action_turn_tracker_.bigBlind();
            break;
        case CHECK:
        case CALL:
        case ALLIN_CALL:
            action_turn_tracker_.checkOrCall();
            break;
        case BET:
        case RAISE:
        case ALLIN_BET:
        case ALLIN_RAISE:
            action_turn_tracker_.betOrRaise();
            break;
        default:
            throw runtime_error("Invalid bet type");
        }
    }

    return result;
}

void HandData::advanceToNextStage() {
    action_turn_tracker_.advanceToNextStage();
    bet_collector_.advanceToNextStage();
    bet_validator_.advanceToNextStage();
    stage_ = (Stage) (stage_ + 1);
}

int HandData::getCurrentPlayerCurrentStageBet() const {
    return getCurrentStageBet(getCurrentPlayerIdx());
}

int HandData::getCurrentStageBet(int player_idx) const {
    return bet_collector_.getCurrentStageBet(player_idx);
}

Hand HandData::getCurrentPlayerHand() const {
    return getPlayerHand(getCurrentPlayerIdx());
}

Hand HandData::getPlayerHand(int player_idx) const {
    return players_[player_idx].hand;
}

int HandData::getPlayerInitialStack(int player_idx) const {
    return players_[player_idx].initial_stack;
}

int HandData::getPlayerStack(int player_idx) const {
    return players_[player_idx].stack;
}

bool HandData::stageFinished() const {
    return getCurrentPlayerIdx() == -1;
}

const vector<int>& HandData::getCommunityCards() const {
    return game_cards_.getCommunityCards();
}

const vector<Hand>& HandData::getHands() const {
    // Since we can't return a reference to a temporary, we'll need to change the interface
    // For now, let's use game_cards but we should consider refactoring this
    return game_cards_.getHands();
}

array<int, 3> HandData::getFlop() const {
    return game_cards_.getFlop();
}

int HandData::getTurn() const {
    return game_cards_.getTurn();
}

int HandData::getRiver() const {
    return game_cards_.getRiver();
}

void HandData::dealPlayerHands(const vector<Hand>& hands) {
    return game_cards_.dealPlayerHands(hands);
}

void HandData::dealPlayerHand(int player_idx, const Hand& hand) {
    return game_cards_.dealPlayerHand(player_idx, hand);
}


bool HandData::allHandsDealt() const {
    return game_cards_.allHandsDealt();
};

vector<Pot> HandData::getPots() const {
    return bet_collector_.getTotalPots();
}

vector<Pot> HandData::getPotsBeforeCurrentStage() const {
    return bet_collector_.getPotsBeforeCurrentStage();
}

bool HandData::handFinished() const {
    return (
        this->stage_ == SHOWDOWN || 
        this->n_players_not_folded_ == 1
    );
}

void HandData::calculateWinnings() {
    if (stage_ == SHOWDOWN) {
        this->hand_ranks_ = game_cards_.getHandRanks();
    } else if (n_players_not_folded_ == 1) {
        this->hand_ranks_ = vector<int>(n_players_, -1);
        for (int i = 0; i < n_players_; i++) {
            if (!players_[i].folded) {
                hand_ranks_[i] = 0;
                break;
            }
        }
    } else {
        throw logic_error("Hand has not finished");
    }

    this->winning_pots_ = bet_collector_.getWinningsPots(
        this->hand_ranks_
    );

    vector<int> winnings = BetCollector::winningsPotsToWinnings(
        n_players_, winning_pots_
    );
    for (int i = 0; i < n_players_; i++) {
        players_[i].stack += winnings[i];
    }
}

vector<int> HandData::getPlayerStacks() const {
    vector<int> stacks;
    for (const auto& player : players_) {
        stacks.push_back(player.stack);
    }
    return stacks;
}


vector<int> HandData::getPlayerInitialStacks() const {
    vector<int> initial_stacks;
    for (const auto& player : players_) {
        initial_stacks.push_back(player.initial_stack);
    }
    return initial_stacks;
}

vector<Pot> HandData::getWinningsPots() const {
    return winning_pots_;
}

vector<int> HandData::getHandRanks() const {
    return hand_ranks_;
}
		
vector<PotEquity> HandData::getPotsEquity() const {
    vector<Pot> pots = getPots();
    vector<PotEquity> pot_equities;

    for (Pot& pot : pots) {
        vector<double> equity = game_cards_.getEquity(pot.players);
        pot_equities.push_back(
            PotEquity{
                std::move(pot), std::move(equity)
            }
        );
    }

    return pot_equities;
}


vector<double> HandData::getEV() const {
    vector<double> ev(n_players_, 0);
    vector<PotEquity> pot_equity = getPotsEquity();
    for (const PotEquity& pe : pot_equity) {
        for (size_t i = 0; i < pe.equity.size(); i++) {
            ev[i] += pe.equity[i] * pe.pot.amount;
        }
    }
    return ev;
}

const vector<int>& HandData::getPlayerBetsTotal() const {
    return bet_collector_.getPlayerBetsTotal();
}

bool HandData::hasPlayerFolded(int player_idx) const {
    return players_[player_idx].folded;
}

vector<bool> HandData::havePlayersFolded() const {
    vector<bool> folded_status;
    for (const auto& player : players_) {
        folded_status.push_back(player.folded);
    }
    return folded_status;
}

bool HandData::allActivePlayersAreAllin() {
    for (const PlayerState& player : players_) {
        if (player.folded) {
            continue; // Skip folded players
        }
        if (!player.allin) {
            return false;
        }
    }
    return true;
}