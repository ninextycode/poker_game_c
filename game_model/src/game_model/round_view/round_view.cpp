#include "game_model/round_view/round_view.h"
#include <algorithm>
#include <stdexcept>
#include <utility>




RoundView::RoundView(RoundData& round_data)
    : round_data_(&round_data),
      cards_view_(round_data),
      bet_view_(round_data),
      turn_order_view_(round_data)
{
}

void RoundView::bind(RoundData& round_data) {
    round_data_ = &round_data;
    cards_view_.bind(round_data);
    bet_view_.bind(round_data);
    turn_order_view_.bind(round_data);
}

void RoundView::initRoundData(
    const std::vector<int>& player_stacks,
    int small_blind,
    int big_blind
) {
    
    if (player_stacks.empty()) {
        throw std::invalid_argument("Round requires at least one player");
    }

    for (int stack : player_stacks) {
        if (stack <= 0) {
            throw std::invalid_argument("Player stack must be positive");
        }
    }

    round_data_->stage_ = PREFLOP;
    round_data_->n_players_ = static_cast<int>(player_stacks.size());
    round_data_->n_players_not_folded_ = static_cast<int>(player_stacks.size());
    round_data_->small_blind_ = small_blind;
    round_data_->big_blind_ = big_blind;

    round_data_->players_.clear();
    for (int stack : player_stacks) {
        round_data_->players_.emplace_back(stack);
    }

    round_data_->winning_pots_.clear();
    round_data_->hand_ranks_.assign(round_data_->n_players_, -1);

    round_data_->current_player_idx_ = 0;
    round_data_->end_player_idx_ = 1;
    round_data_->small_blind_idx_ = 0;
    round_data_->big_blind_idx_ = 1;

    if (round_data_->n_players_ == 2) {
        round_data_->current_player_idx_ = 1;
        round_data_->small_blind_idx_ = 1;
        round_data_->big_blind_idx_ = 0;
        round_data_->end_player_idx_ = 0;
    }

    round_data_->to_call_ = round_data_->big_blind_;
    round_data_->min_raise_to_ = 2 * round_data_->big_blind_;
    round_data_->need_small_blind_ = true;
    round_data_->need_big_blind_ = true;

    round_data_->current_round_player_bets_.assign(round_data_->n_players_, 0);
    round_data_->prev_rounds_player_bets_.assign(round_data_->n_players_, 0);
    round_data_->total_player_bets_.assign(round_data_->n_players_, 0);

    round_data_->community_cards_.clear();
    round_data_->n_hands_dealt_ = 0;

    round_data_->last_possible_raiser_idx_ = -1;
    round_data_->only_call_possible_ = false;

    bet_view_.updateEffectiveAllInBetSize();
}

int RoundView::getCurrentPlayerStack() const {
    return getPlayerStack(getCurrentPlayerIdx());
}

int RoundView::getBigBlindValue() const {
    return round_data_->big_blind_;
}

int RoundView::getSmallBlindValue() const {
    return round_data_->small_blind_;
}

int RoundView::getNumberOfPlayers() const {
    return round_data_->n_players_;
}

Stage RoundView::getCurrentStage() const {
    return round_data_->stage_;
}

int RoundView::getValueToCall() const {
    return bet_view_.getValueToCall();
}

int RoundView::getCurrentPlayerValueToCall() const {
    return getValueToCall() - getCurrentPlayerCurrentStageBet();
}

int RoundView::getMinRaiseTo() const {
    return bet_view_.getMinRaiseTo();
}

int RoundView::getCurrentPlayerMinRaiseBy() const {
    int min_raise_to = getMinRaiseTo();
    if (min_raise_to == -1) { return -1; }
    return min_raise_to - getCurrentPlayerCurrentStageBet();
}

bool RoundView::onlyCallOrFold() const {
    return bet_view_.onlyCallOrFold();
}

bool RoundView::canBet(int player_idx) const {
    return (
        !round_data_->players_[player_idx].allin &&
        !round_data_->players_[player_idx].folded
    );
}

bool RoundView::blindsPosted() const {
    return !(needSmallBlind() || needBigBlind());
}

bool RoundView::needSmallBlind() const {
    return bet_view_.needSmallBlind();
}

bool RoundView::needBigBlind() const {
    return bet_view_.needBigBlind();
}

void RoundView::postBlinds() {
    postSmallBlind();
    postBigBlind();
}

BetResult RoundView::postSmallBlind() {
    if (!bet_view_.needSmallBlind()) {
        throw logic_error("Small blind not needed");
    }
    int stack = round_data_->players_[getCurrentPlayerIdx()].stack;
    int bet = min(stack, round_data_->small_blind_);
    return collectBet(bet);
}

BetResult RoundView::postBigBlind() {
    if (!bet_view_.needBigBlind()) {
        throw logic_error("Big blind not needed");
    }
    int stack = round_data_->players_[getCurrentPlayerIdx()].stack;
    int bet = min(stack, round_data_->big_blind_);
    return collectBet(bet);
}

void RoundView::advanceToFlop(int card1, int card2, int card3) {
    advanceToNextStage();
    cards_view_.setFlop(card1, card2, card3);
}

void RoundView::advanceToTurn(int card) {
    advanceToNextStage();
    cards_view_.setTurn(card);
}

void RoundView::advanceToRiver(int card) {
    advanceToNextStage();
    cards_view_.setRiver(card);
}

void RoundView::advanceToShowdown() {
    advanceToNextStage();
}

int RoundView::getCurrentPlayerIdx() const {
    return round_data_->current_player_idx_;
}

BetResult RoundView::collectBet(int amount) {
    BetResult result;

    int player_idx = getCurrentPlayerIdx();
    BetType bet_type = bet_view_.decideBetType(player_idx, amount);
    result.bet_type = bet_type;

    if (bet_type == WRONG_STATE) {
        result.bet_value = -1;
        result.player_stage_bet = -1;
        result.new_stack = -1;
        return result;

    } else if (bet_type == WRONG_VALUE) {
        result.bet_value = -1;
        result.player_stage_bet = getCurrentStageBet(player_idx);
        result.new_stack = round_data_->players_[player_idx].stack;
        return result;

    } else if (bet_type == FOLD) {
        round_data_->players_[player_idx].folded = true;
        round_data_->n_players_not_folded_ -= 1;

        turn_order_view_.fold();

        result.bet_value = 0;
        result.player_stage_bet = getCurrentStageBet(player_idx);
        result.new_stack = round_data_->players_[player_idx].stack;
        return result;

    } else {
        bet_view_.collectBet(player_idx, amount, bet_type);

        result.bet_value = amount;
        result.player_stage_bet = getCurrentStageBet(player_idx);
        result.new_stack = round_data_->players_[player_idx].stack;

        switch (bet_type) {
        case SMALL_BLIND:
        case SMALL_BLIND_ALLIN:
            turn_order_view_.smallBlind();
            break;
        case BIG_BLIND:
            turn_order_view_.bigBlind();
            break;
        case BIG_BLIND_ALLIN:
            turn_order_view_.bigBlindAllIn();
            break;
        case CHECK:
        case CALL:
        case ALLIN_CALL:
            turn_order_view_.checkOrCall();
            break;
        case BET:
        case RAISE:
        case ALLIN_BET:
        case ALLIN_RAISE:
            turn_order_view_.betOrRaise();
            break;
        default:
            throw runtime_error("Invalid bet type");
        }
    }

    return result;
}

void RoundView::advanceToNextStage() {
    if (!stageFinished()) {
        throw logic_error("Stage " + to_string(round_data_->stage_) + " is not finished");
    }
    turn_order_view_.advanceToNextStage();
    bet_view_.advanceToNextStage();
    round_data_->stage_ = static_cast<Stage>(round_data_->stage_ + 1);
}

void RoundView::dealPlayerHands(const vector<Hand>& hands) {
    cards_view_.dealPlayerHands(hands);
}

void RoundView::dealPlayerHand(int player_idx, const Hand& hand) {
    cards_view_.dealPlayerHand(player_idx, hand);
}

bool RoundView::allHandsDealt() const {
    return cards_view_.allHandsDealt();
}

bool RoundView::stageFinished() const {
    return getCurrentPlayerIdx() == -1;
}

const vector<int>& RoundView::getCommunityCards() const {
    return cards_view_.getCommunityCards();
}

const vector<Hand>& RoundView::getHands() const {
    return cards_view_.getHands();
}

array<int, 3> RoundView::getFlop() const {
    return cards_view_.getFlop();
}

int RoundView::getTurn() const {
    return cards_view_.getTurn();
}

int RoundView::getRiver() const {
    return cards_view_.getRiver();
}

Hand RoundView::getPlayerHand(int player_idx) const {
    return round_data_->players_[player_idx].hand;
}

int RoundView::getPlayerStack(int player_idx) const {
    return round_data_->players_[player_idx].stack;
}

int RoundView::getPlayerInitialStack(int player_idx) const {
    return round_data_->players_[player_idx].initial_stack;
}

int RoundView::getCurrentStageBet(int player_idx) const {
    return bet_view_.getCurrentStageBet(player_idx);
}

const vector<int>& RoundView::getPlayerBets() const {
    return bet_view_.getPlayerBetsTotal();
}

Hand RoundView::getCurrentPlayerHand() const {
    return getPlayerHand(getCurrentPlayerIdx());
}

int RoundView::getCurrentPlayerCurrentStageBet() const {
    return getCurrentStageBet(getCurrentPlayerIdx());
}

int RoundView::getNumberOfPlayersNotFolded() const {
    return round_data_->n_players_not_folded_;
}

int RoundView::getTotalPot() const {
    return bet_view_.getTotalPot();
}

vector<Pot> RoundView::getPots() const {
    return bet_view_.getTotalPots();
}

vector<Pot> RoundView::getPotsBeforeCurrentStage() const {
    return bet_view_.getPotsBeforeCurrentStage();
}

vector<PotEquity> RoundView::getPotsEquity() const {
    vector<Pot> pots = getPots();
    vector<PotEquity> pot_equities;

    for (Pot& pot : pots) {
        vector<double> equity = cards_view_.getEquity(pot.players);
        pot_equities.push_back(
            PotEquity{std::move(pot), std::move(equity)}
        );
    }

    return pot_equities;
}


vector<double> RoundView::getExpectedStackChange() const {
    vector<double> ev_change = getExpectedStack();
    for (int i = 0; i < round_data_->n_players_; i++) {
        ev_change[i] = ev_change[i] - getPlayerInitialStack(i);
    }
    return ev_change;
}

vector<double> RoundView::getExpectedStack() const {
    vector<double> ev(round_data_->n_players_, 0);

    if (areWinningsDistributed()) {
        for (int i = 0; i < round_data_->n_players_; i++) {
            ev[i] = getPlayerStack(i);
        }
        return ev;
    }

    vector<PotEquity> pot_equity = getPotsEquity();
    for (const PotEquity& pe : pot_equity) {
        for (size_t i = 0; i < pe.equity.size(); i++) {
            int player_idx = pe.pot.players[i];
            ev[player_idx] += pe.equity[i] * pe.pot.amount;
        }
    }
    for (int i = 0; i < round_data_->n_players_; i++) {
        ev[i] = getPlayerStack(i) + ev[i];
    }
    return ev;
}

bool RoundView::roundFinished() const {
    return (
        round_data_->stage_ == SHOWDOWN ||
        round_data_->n_players_not_folded_ == 1
    );
}

void RoundView::distributeWinnings() {
    if (!roundFinished()) {
        throw logic_error("Round has not finished, cannot calculate winnings");
    }

    if (areWinningsDistributed()) {
        throw logic_error("Winnings already calculated");
    }

    if (round_data_->stage_ == SHOWDOWN) {
        round_data_->hand_ranks_ = cards_view_.getHandRanks();
    } else if (round_data_->n_players_not_folded_ == 1) {
        round_data_->hand_ranks_ = vector<int>(round_data_->n_players_, -1);
        for (int i = 0; i < round_data_->n_players_; i++) {
            if (!round_data_->players_[i].folded) {
                round_data_->hand_ranks_[i] = 0;
                break;
            }
        }
    } else {
        throw logic_error("Round has not finished, cannot calculate winnings");
    }

    round_data_->winning_pots_ = bet_view_.getWinningsPots(round_data_->hand_ranks_);

    vector<int> winnings = BetView::winningsPotsToWinnings(
        round_data_->n_players_, round_data_->winning_pots_
    );
    for (int i = 0; i < round_data_->n_players_; i++) {
        round_data_->players_[i].stack += winnings[i];
    }
}

bool RoundView::areWinningsDistributed() const {
    return round_data_->winning_pots_.size() > 0;
}

vector<Pot> RoundView::getWinningsPots() const {
    return round_data_->winning_pots_;
}

vector<int> RoundView::getHandRanks() const {
    return round_data_->hand_ranks_;
}

vector<int> RoundView::getPlayerStacks() const {
    vector<int> stacks;
    for (const auto& player : round_data_->players_) {
        stacks.push_back(player.stack);
    }
    return stacks;
}

vector<int> RoundView::getPlayerInitialStacks() const {
    vector<int> initial_stacks;
    for (const auto& player : round_data_->players_) {
        initial_stacks.push_back(player.initial_stack);
    }
    return initial_stacks;
}

bool RoundView::hasPlayerFolded(int player_idx) const {
    return round_data_->players_[player_idx].folded;
}

vector<bool> RoundView::havePlayersFolded() const {
    vector<bool> folded_status;
    for (const auto& player : round_data_->players_) {
        folded_status.push_back(player.folded);
    }
    return folded_status;
}

bool RoundView::allActivePlayersAreAllin() const {
    return bet_view_.allActivePlayersAreAllin();
}

int RoundView::getEffectiveAllInTotalBetSize() const {
    return bet_view_.getEffectiveAllInTotalBetSize();
}

int RoundView::getCurrentPlayerEffectiveStack() const {
    return bet_view_.getCurrentPlayerEffectiveStack();
}