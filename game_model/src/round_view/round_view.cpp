#include "round_view/round_view.h"
#include "hand_data/bet_type.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

double RoundView::chipsToBB(int chips) const {
    return chipsToBB(static_cast<double>(chips));
}

double RoundView::chipsToBB(double chips) const {
    return chips / static_cast<double>(getBigBlindValue());
}

vector<Pot<double>> RoundView::potsChipsToBB(const vector<Pot<int>>& pots) const {
    vector<Pot<double>> out;
    out.reserve(pots.size());
    for (const Pot<int>& p : pots) {
        out.emplace_back(p.players, chipsToBB(p.amount));
    }
    return out;
}

vector<double> RoundView::chipsVectorToBB(const vector<int>& chips) const {
    vector<double> out;
    out.reserve(chips.size());
    for (int chip : chips) {
        out.push_back(chipsToBB(chip));
    }
    return out;
}

RoundView::RoundView(RoundData& round_data)
    : AbstractRoundDataView(round_data),
      cards_view_(round_data),
      bet_view_(round_data),
      turn_order_view_(round_data)
{
}

void RoundView::bind(RoundData& round_data) {
    AbstractRoundDataView::bind(round_data);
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

    data_ref().stage_ = PREFLOP;
    data_ref().n_players_ = static_cast<int>(player_stacks.size());
    data_ref().n_players_not_folded_ = static_cast<int>(player_stacks.size());
    data_ref().small_blind_ = small_blind;
    data_ref().big_blind_ = big_blind;

    data_ref().players_data_.init(player_stacks);

    data_ref().winning_pots_.clear();
    data_ref().hand_ranks_.assign(data_ref().n_players_, -1);

    data_ref().current_player_idx_ = 0;
    data_ref().end_player_idx_ = 1;
    data_ref().small_blind_idx_ = 0;
    data_ref().big_blind_idx_ = 1;

    if (data_ref().n_players_ == 2) {
        data_ref().current_player_idx_ = 1;
        data_ref().small_blind_idx_ = 1;
        data_ref().big_blind_idx_ = 0;
        data_ref().end_player_idx_ = 0;
    }

    data_ref().to_call_ = data_ref().big_blind_;
    data_ref().min_raise_to_ = 2 * data_ref().big_blind_;
    data_ref().need_small_blind_ = true;
    data_ref().need_big_blind_ = true;

    data_ref().current_round_player_bets_.assign(data_ref().n_players_, 0);
    data_ref().prev_rounds_player_bets_.assign(data_ref().n_players_, 0);
    data_ref().total_player_bets_.assign(data_ref().n_players_, 0);
    // data_ref().all_players_round_actions_ = initialRoundActionHistory(data_ref().n_players_);
    // data_ref().round_actions_history_ = initialRoundActions();
    data_ref().voluntary_action_history_ = initialRoundActions();
    data_ref().voluntary_action_history_player_idx_ = initialRoundActions();

    data_ref().community_cards_.clear();
    data_ref().n_hands_dealt_ = 0;

    data_ref().last_possible_raiser_idx_ = -1;
    data_ref().only_call_possible_ = false;

    bet_view_.updateEffectiveAllInBetSize();
}

int RoundView::getCurrentPlayerStackChips() const {
    return getPlayerStackChips(getCurrentPlayerIdx());
}

int RoundView::getBigBlindValue() const {
    return data_ref().big_blind_;
}

int RoundView::getSmallBlindValue() const {
    return data_ref().small_blind_;
}

int RoundView::getSmallBlindPlayerIdx() const {
    return data_ref().small_blind_idx_;
}

int RoundView::getBigBlindPlayerIdx() const {
    return data_ref().big_blind_idx_;
}

int RoundView::getNumberOfPlayers() const {
    return data_ref().n_players_;
}

Stage RoundView::getCurrentStage() const {
    return data_ref().stage_;
}

int RoundView::getValueToCall() const {
    return bet_view_.getValueToCallChips();
}

int RoundView::getCurrentPlayerValueToCall() const {
    return getValueToCall() - getCurrentPlayerCurrentStageBet();
}

int RoundView::getMinRaiseTo() const {
    return bet_view_.getMinRaiseToChips();
}

int RoundView::getCurrentPlayerMinRaisePutIn() const {
    int min_raise_to = getMinRaiseTo();
    if (min_raise_to == -1) { return -1; }
    return min_raise_to - getCurrentPlayerCurrentStageBet();
}

bool RoundView::onlyCallOrFold() const {
    return bet_view_.onlyCallOrFold();
}

bool RoundView::canBet(int player_idx) const {
    return (
        !data_ref().players_data_.allin[player_idx] &&
        !data_ref().players_data_.folded[player_idx]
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

bool RoundView::currentPlayerFacingRaise() const {
    // need to handle the preflop caes where players are facing blinds - not raises 
    if (getCurrentStage() == PREFLOP) {
        return getCurrentPlayerValueToCall() > 0 && getValueToCall() > getBigBlindValue();
    } else {
        return getCurrentPlayerValueToCall() > 0;
    }
}

void RoundView::postBlinds() {
    postSmallBlind();
    postBigBlind();
}

BetResult RoundView::postSmallBlind() {
    if (!bet_view_.needSmallBlind()) {
        throw logic_error("Small blind not needed");
    }
    int stack = data_ref().players_data_.stack[getCurrentPlayerIdx()];
    int bet = min(stack, data_ref().small_blind_);
    return collectBet(bet);
}

BetResult RoundView::postBigBlind() {
    if (!bet_view_.needBigBlind()) {
        throw logic_error("Big blind not needed");
    }
    int stack = data_ref().players_data_.stack[getCurrentPlayerIdx()];
    int bet = min(stack, data_ref().big_blind_);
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
    return data_ref().current_player_idx_;
}

BetType RoundView::decideCurrentPlayerBetType(int increment) const {
    int player_idx = getCurrentPlayerIdx();
    return bet_view_.decideBetType(player_idx, increment);
}

BetResult RoundView::collectBet(int increment) {
    BetResult result;

    int player_idx = getCurrentPlayerIdx();
    BetType bet_type = bet_view_.decideBetType(player_idx, increment);
    result.bet_type = bet_type;

    if (bet_type == WRONG_STATE) {
        result.bet_value = -1;
        result.player_stage_bet = -1;
        result.new_stack = -1;
        return result;

    } else if (bet_type == WRONG_VALUE) {
        result.bet_value = -1;
        result.player_stage_bet = getPlayerBetChipsCurrentStage(player_idx);
        result.new_stack = data_ref().players_data_.stack[player_idx];
        return result;

    }

    // data_ref().all_players_round_actions_[player_idx][data_ref().stage_].push_back(increment);
    // data_ref().round_actions_history_[data_ref().stage_].push_back(increment);
    // `increment` is extra chips for this action: BetView::decideBetType uses
    // getPlayerBetChipsCurrentStage(player_idx) + increment as the candidate street total, and
    // BetView::collectBet does current_round_player_bets_[player_idx] += increment.
    if (!isBlind(bet_type)) {
        data_ref().voluntary_action_history_[data_ref().stage_].push_back(increment);
        data_ref().voluntary_action_history_player_idx_[data_ref().stage_].push_back(player_idx);
    }

    if (bet_type == FOLD) {
        data_ref().players_data_.folded[player_idx] = true;
        data_ref().n_players_not_folded_ -= 1;

        turn_order_view_.fold();

        result.bet_value = 0;
        result.player_stage_bet = getPlayerBetChipsCurrentStage(player_idx);
        result.new_stack = data_ref().players_data_.stack[player_idx];
        return result;

    } else {
        bet_view_.collectBet(player_idx, increment, bet_type);

        result.bet_value = increment;
        result.player_stage_bet = getPlayerBetChipsCurrentStage(player_idx);
        result.new_stack = data_ref().players_data_.stack[player_idx];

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
        throw logic_error("Stage " + to_string(data_ref().stage_) + " is not finished");
    }
    turn_order_view_.advanceToNextStage();
    bet_view_.advanceToNextStage();
    data_ref().stage_ = static_cast<Stage>(data_ref().stage_ + 1);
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

const vector<uint8_t>& RoundView::getCommunityCards() const {
    return cards_view_.getCommunityCards();
}

const vector<Hand>& RoundView::getHands() const {
    return cards_view_.getHands();
}

array<uint8_t, 3> RoundView::getFlop() const {
    return cards_view_.getFlop();
}

uint8_t RoundView::getTurn() const {
    return cards_view_.getTurn();
}

uint8_t RoundView::getRiver() const {
    return cards_view_.getRiver();
}

const Hand& RoundView::getPlayerHand(int player_idx) const {
    return data_ref().players_data_.hand[player_idx];
}

int RoundView::getPlayerStackChips(int player_idx) const {
    return data_ref().players_data_.stack[player_idx];
}

int RoundView::getPlayerInitialStackChips(int player_idx) const {
    return data_ref().players_data_.initial_stack[player_idx];
}

int RoundView::getPlayerBetChipsCurrentStage(int player_idx) const {
    return bet_view_.getPlayerBetChipsCurrentStage(player_idx);
}

double RoundView::getPlayerBetBBCurrentStage(int player_idx) const {
    return chipsToBB(getPlayerBetChipsCurrentStage(player_idx));
}

const vector<int>& RoundView::getPlayerBetsChipsCurrentStage() const {
    return bet_view_.getPlayerBetsChipsCurrentStage();
}

const vector<int>& RoundView::getPlayerBetsChipsTotal() const {
    return bet_view_.getPlayerBetsChipsTotal();
}

vector<double> RoundView::getPlayerBetsBBCurrentStage() const {
    return chipsVectorToBB(getPlayerBetsChipsCurrentStage());
}

vector<double> RoundView::getPlayerBetsBBTotal() const {
    return chipsVectorToBB(getPlayerBetsChipsTotal());
}

const RoundActions& RoundView::getVoluntaryActionHistory() const {
    return data_ref().voluntary_action_history_;
}

const RoundActions& RoundView::getVoluntaryActionHistoryPlayerIdx() const {
    return data_ref().voluntary_action_history_player_idx_;
}

const Hand& RoundView::getCurrentPlayerHand() const {
    return getPlayerHand(getCurrentPlayerIdx());
}

int RoundView::getCurrentPlayerCurrentStageBet() const {
    return getPlayerBetChipsCurrentStage(getCurrentPlayerIdx());
}

int RoundView::getNumberOfPlayersNotFolded() const {
    return data_ref().n_players_not_folded_;
}

int RoundView::getTotalPotChips() const {
    return bet_view_.getTotalPotChips();
}

double RoundView::getTotalPotBB() const {
    return chipsToBB(getTotalPotChips());
}

vector<Pot<int>> RoundView::getPotsChips() const {
    return bet_view_.getPotsChips();
}

vector<Pot<double>> RoundView::getPotsBB() const {
    return potsChipsToBB(getPotsChips());
}

vector<Pot<int>> RoundView::getPotsChipsBeforeCurrentStage() const {
    return bet_view_.getPotsChipsBeforeCurrentStage();
}

vector<Pot<double>> RoundView::getPotsBBBeforeCurrentStage() const {
    return potsChipsToBB(getPotsChipsBeforeCurrentStage());
}

vector<PotEquity> RoundView::getPotsEquity() const {
    vector<Pot<int>> pots = getPotsChips();
    vector<PotEquity> pot_equities;

    for (Pot<int>& pot : pots) {
        vector<double> equity = cards_view_.getEquity(pot.players);
        pot_equities.push_back(
            PotEquity{std::move(pot), std::move(equity)}
        );
    }

    return pot_equities;
}


vector<double> RoundView::getExpectedStackChipsChange() const {
    vector<double> ev_change = getExpectedStack();
    for (int i = 0; i < data_ref().n_players_; i++) {
        ev_change[i] = ev_change[i] - getPlayerInitialStackChips(i);
    }
    return ev_change;
}

vector<double> RoundView::getExpectedStackBBChange() const {
    vector<double> ev_change = getExpectedStackChipsChange();
    for (int i = 0; i < data_ref().n_players_; i++) {
        ev_change[i] = chipsToBB(ev_change[i]);
    }
    return ev_change;
}

vector<double> RoundView::getExpectedStack() const {
    vector<double> ev(data_ref().n_players_, 0);

    if (areWinningsDistributed()) {
        for (int i = 0; i < data_ref().n_players_; i++) {
            ev[i] = getPlayerStackChips(i);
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
    for (int i = 0; i < data_ref().n_players_; i++) {
        ev[i] = getPlayerStackChips(i) + ev[i];
    }
    return ev;
}

bool RoundView::roundFinished() const {
    return (
        data_ref().stage_ == SHOWDOWN ||
        data_ref().n_players_not_folded_ == 1
    );
}

void RoundView::distributeWinnings() {
    if (!roundFinished()) {
        throw logic_error("Round has not finished, cannot calculate winnings");
    }

    if (areWinningsDistributed()) {
        throw logic_error("Winnings already calculated");
    }

    if (data_ref().stage_ == SHOWDOWN) {
        data_ref().hand_ranks_ = cards_view_.getHandRanks();
    } else if (data_ref().n_players_not_folded_ == 1) {
        data_ref().hand_ranks_ = vector<int>(data_ref().n_players_, -1);
        for (int i = 0; i < data_ref().n_players_; i++) {
            if (!data_ref().players_data_.folded[i]) {
                data_ref().hand_ranks_[i] = 0;
                break;
            }
        }
    } else {
        throw logic_error("Round has not finished, cannot calculate winnings");
    }

    data_ref().winning_pots_ = bet_view_.getWinningsPotsChips(data_ref().hand_ranks_);

    vector<int> winnings = BetView::winningsPotsToWinnings(
        data_ref().n_players_, data_ref().winning_pots_
    );
    for (int i = 0; i < data_ref().n_players_; i++) {
        data_ref().players_data_.stack[i] += winnings[i];
    }
}

bool RoundView::areWinningsDistributed() const {
    return data_ref().winning_pots_.size() > 0;
}

vector<Pot<int>> RoundView::getWinningsPotsChips() const {
    return data_ref().winning_pots_;
}

vector<Pot<double>> RoundView::getWinningsPotsBB() const {
    return potsChipsToBB(getWinningsPotsChips());
}

vector<int> RoundView::getHandRanks() const {
    return data_ref().hand_ranks_;
}

const vector<int>& RoundView::getPlayerStacks() const {
    return data_ref().players_data_.stack;
}

const vector<int>& RoundView::getPlayerInitialStacks() const {
    return data_ref().players_data_.initial_stack;
}

bool RoundView::hasPlayerFolded(int player_idx) const {
    return data_ref().players_data_.folded[player_idx];
}

vector<bool> RoundView::havePlayersFolded() const {
    return data_ref().players_data_.folded;
}

vector<int> RoundView::getPlayersNotFolded() const {
    vector<int> not_folded;
    for (int i = 0; i < data_ref().n_players_; i++) {
        if (!data_ref().players_data_.folded[i]) {
            not_folded.push_back(i);
        }
    }
    return not_folded;
}

bool RoundView::allActivePlayersAreAllin() const {
    return bet_view_.allActivePlayersAreAllin();
}

int RoundView::getEffectiveAllInTotalBetSize() const {
    return bet_view_.getEffectiveAllInTotalBetSizeChips();
}

int RoundView::getCurrentPlayerEffectiveStack() const {
    return bet_view_.getCurrentPlayerEffectiveStackChips();
}
