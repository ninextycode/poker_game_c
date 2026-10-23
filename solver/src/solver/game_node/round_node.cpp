#include "solver/game_node/round_node.h"
#include "abstract/nodes/game_node.h"
#include "hand_data/card.h"
#include "round_view/round_data.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include "hand_data/stage.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <iostream>


array<bool, 52> RoundNode::availableCardsFromRound(const RoundView& round_view) {
    vector<Hand> hands = round_view.getHands();
    array<bool, 52> available_cards{};
    available_cards.fill(true);
    for (const Hand& hand : hands) {
        if (hand[0] != Card::NOT_SET) {
            available_cards[hand[0]] = false;
        }
        if (hand[1] != Card::NOT_SET) {
            available_cards[hand[1]] = false;
        }
    }

    const vector<uint8_t>& board = round_view.getCommunityCards();
    for (uint8_t card : board) {
        if (card != Card::NOT_SET) {
            available_cards[card] = false;
        }
    }
    return available_cards;
}


GameNode::Type RoundNode::getType(
    const RoundView& round_view,
    int hands_deal_counter
) {
    if (round_view.roundFinished()) {
        return Type::Terminal;
    }
    if (round_view.allActivePlayersAreAllin()) {
        return Type::Terminal;  // after allin use expected stack change as utilities
    }

    if (round_view.stageFinished()) {
        return Type::Chance;
    }

    const int n = round_view.getNumberOfPlayers();
    const bool hole_dealing_done =
        round_view.allHandsDealt() || hands_deal_counter >= n;
    if (!hole_dealing_done) {
        return Type::Chance;
    }

    return Type::Decision;
}

RoundNode::ActionType RoundNode::getActionType(
    const RoundView& round_view,
    GameNode::Type node_type,
    int hands_deal_counter
) {
    if (node_type == Type::Decision) {
        return ActionType::MAKE_BET;
    }

    if (node_type == Type::Chance) {
        const int n = round_view.getNumberOfPlayers();
        const bool hole_dealing_done =
            round_view.allHandsDealt() || hands_deal_counter >= n;
        if (!hole_dealing_done) {
            return ActionType::DEAL_HAND;
        }

        switch (round_view.getCurrentStage()) {
        case Stage::PREFLOP:
            return ActionType::DEAL_FLOP;
        case Stage::FLOP:
            return ActionType::DEAL_TURN;
        case Stage::TURN:
            return ActionType::DEAL_RIVER;
        default:
            throw logic_error("Invalid stage for card dealing");
        }
    }

    if (node_type == Type::Terminal) {
        return ActionType::END;
    }

    throw logic_error("Cannot determine action type");
}


shared_ptr<const RoundNode> RoundNode::applyInitialActions(
    double starting_stack,
    int n_players,
    shared_ptr<ActionIdAsChipsMapper> bet_size_rules,
    vector<Hand> hands,
    vector<int> preflop_bets,
    optional<array<uint8_t, 3>> flop,
    vector<int> flop_bets,
    uint8_t turn,
    vector<int> turn_bets,
    uint8_t river,
    vector<int> river_bets
) {
    shared_ptr<const RoundNode> cur = make_shared<RoundNode>(
        starting_stack, n_players, bet_size_rules
    );

    vector<bool> has_data {
        !hands.empty(),
        !preflop_bets.empty(),
        flop.has_value(),
        !flop_bets.empty(),
        turn != Card::NOT_SET,
        !turn_bets.empty(),
        river != Card::NOT_SET,
        !river_bets.empty()
    };

    // check that there are no "true" values after the first "false" value
    for (size_t i = 0; i < has_data.size(); ++i) {
        if (!has_data[i]) {
            for (size_t j = i + 1; j < has_data.size(); ++j) {
                if (has_data[j]) {
                    throw logic_error("Earlier stage data is missing, but later stage data is present");
                }
            }
        }
    }

    if (hands.empty()) {
        return cur;
    }

    if (int(hands.size()) != n_players) {
        throw logic_error("RoundNode::applyInitialActions: hands must be empty or have n_players elements");
    }

    for (int p = 0; p < n_players; ++p) {
        bool skip_deal = hands[p] == EMPTY_HAND;
        if (skip_deal) {
            cur = cur->skipDealHand();
        } else {
            int action = hands[p].sorted().toBase52();
            cur = cur->applyActionTyped(action);
        }
    }

    if (!preflop_bets.empty()) {
        cur = cur->applyStageBets(preflop_bets);
    } else {
        return cur;
    }

    if (flop.has_value()) {
        array<uint8_t, 3> flop_cards = *flop;
        sort(flop_cards.begin(), flop_cards.end());
        int action = flop_cards[0] * 52 * 52 + flop_cards[1] * 52 + flop_cards[2];
        cur = cur->applyActionTyped(action);
    } else {
        return cur; 
    }

    if (!flop_bets.empty()) {
        cur = cur->applyStageBets(flop_bets);
    } else {
        return cur;
    }

    if (turn != Card::NOT_SET) {
        cur = cur->applyActionTyped(turn);
    } else {
        return cur;
    }

    if (river != Card::NOT_SET) {
        int action = river;
        cur = cur->applyActionTyped(action);
    } else {
        return cur;
    }

    if (!river_bets.empty()) {
        cur = cur->applyStageBets(river_bets);
    } else {
        return cur;
    }

    return cur;
}

RoundNode::RoundNode(
    double starting_stack, int n_players,
    shared_ptr<ActionIdAsChipsMapper> bet_size_rules
):
    bet_size_rules_(std::move(bet_size_rules)),

    round_(
        Round(
            vector<int>(n_players, round(starting_stack * BIG_BLIND_SIZE)),
            SMALL_BLIND_SIZE, BIG_BLIND_SIZE
        )
    ),
    available_cards_(ALL_TRUE),
    action_type_(ActionType::DEAL_HAND),
    hands_deal_counter_(-1),
    node_type_(Type::Chance),  // first action is to distribute hands
    terminal_utilities_chips_(
        vector<double>(round_.view().getNumberOfPlayers(), 0.0)
    ),
    chance_probabilities_(),
    legal_actions_({})
{
    postBlinds();
    hands_deal_counter_ = 0;
    computeDealHandActions();
    computeChanceProbabilities();
}

void RoundNode::postBlinds() { 
    auto& view = round_.view();
    view.postSmallBlind();
    view.postBigBlind();
}



RoundNode::RoundNode(
    shared_ptr<ActionIdAsChipsMapper> bet_size_rules,
    Round&& round,
    array<bool, 52>&& available_cards,
    int hands_deal_counter,
    bool single_chance_action
):
    bet_size_rules_(bet_size_rules),
    round_(std::move(round)),
    available_cards_(std::move(available_cards)),
    action_type_(ActionType::END),
    hands_deal_counter_(hands_deal_counter),
    node_type_(Type::Terminal),
    terminal_utilities_chips_({}),
    chance_probabilities_({}),
    legal_actions_({})
{

    node_type_ = getType(round_.view(), hands_deal_counter_);
    action_type_ = getActionType(round_.view(), node_type_, hands_deal_counter_);

    if (node_type_ == Type::Chance && single_chance_action) {
        computeSingleLegalAction();
    } else {
        computeLegalActions();
    }

    if (node_type_ == Type::Chance) {
        computeChanceProbabilities();
    }
    if (node_type_ == Type::Terminal) {
        // computeAndAssignUtilities();
        // do not compute utilities by default
        // TODO - review the effects
        // effect observed
        // minimal tree - fully-materialised, non-hollow, 
        // that is build with chanse nodes and that stores its own cards - fails
        // as it expects utilities to be known 
        // - fixed with computeAndReturnUtilities method
    }
}

RoundNode::RoundNode(
    const RoundNode& other
):
    bet_size_rules_(other.bet_size_rules_),
    round_(other.round_),
    available_cards_(other.available_cards_),
    action_type_(other.action_type_),
    hands_deal_counter_(other.hands_deal_counter_),
    node_type_(other.node_type_),
    terminal_utilities_chips_(other.terminal_utilities_chips_),
    chance_probabilities_(other.chance_probabilities_),
    legal_actions_(other.legal_actions_) {
}

GameNode::Type RoundNode::getType() const {
    return node_type_;
}

RoundNode::ActionType RoundNode::getActionType() const {
    return action_type_;
}

vector<double> RoundNode::getTerminalUtilitiesBB() const {
    const vector<double>& terminal_utilities_chips = getTerminalUtilitiesChips();
    vector<double> terminal_utilities_bb;
    terminal_utilities_bb.reserve(terminal_utilities_chips.size());
    for (double utility : terminal_utilities_chips) {
        terminal_utilities_bb.push_back(round_.view().chipsToBB(utility));
    }
    return terminal_utilities_bb;
}

const vector<double>& RoundNode::getTerminalUtilitiesChips() const {
    if (node_type_ != Type::Terminal) {
        throw logic_error("RoundNode::getTerminalUtilitiesChips requires a terminal node");
    } else {
        if (terminal_utilities_chips_.empty()) {
            throw logic_error(
                "RoundNode::getTerminalUtilitiesChips: "
                "terminal utilities not computed, call computeAndAssignUtilities() first"
            );
        }
    }

    return terminal_utilities_chips_;
}

const vector<double>& RoundNode::getChanceProbabilities() const {
    return chance_probabilities_;
}

const vector<int>& RoundNode::getLegalActions() const {
    return legal_actions_;
}


shared_ptr<const RoundNode> RoundNode::applyActionTyped(int action) const {
    Round updated_round = round_;
    array<bool, 52> updated_available_cards = available_cards_;
    applyActionToRound(
        updated_round,
        updated_available_cards,
        action_type_,
        action
    );

    int child_hole_counter = hands_deal_counter_;
    if (action_type_ == ActionType::DEAL_HAND) {
        child_hole_counter++;
    }

    return make_shared<RoundNode>(
        bet_size_rules_,
        std::move(updated_round),
        std::move(updated_available_cards),
        child_hole_counter,
        false
    );
}

shared_ptr<const RoundNode> RoundNode::applyActionLimitChances(int action) const {
    Round updated_round = round_;
    array<bool, 52> updated_available_cards = available_cards_;
    applyActionToRound(
        updated_round,
        updated_available_cards,
        action_type_,
        action
    );

    int child_hole_counter = hands_deal_counter_;
    if (action_type_ == ActionType::DEAL_HAND) {
        child_hole_counter++;
    }

    return make_shared<RoundNode>(
        bet_size_rules_,
        std::move(updated_round),
        std::move(updated_available_cards),
        child_hole_counter,
        true
    );
}

shared_ptr<const RoundNode> RoundNode::applyStageBets(
    const vector<int>& bets,
    bool limit_chances
) const {
    if (node_type_ != Type::Decision || action_type_ != ActionType::MAKE_BET) {
        throw logic_error("RoundNode::applyStageBets requires a betting decision node");
    }
    Round r = round_;
    array<bool, 52> cards = available_cards_;
    for (size_t i = 0; i < bets.size(); ++i) {
        if (r.view().getCurrentPlayerIdx() < 0) {
            throw logic_error("RoundNode::applyStageBets: no player to act");
        }
        if (r.view().getCurrentStage() == Stage::SHOWDOWN) {
            throw logic_error("RoundNode::applyStageBets: unexpected showdown");
        }
        r.view().collectBet(bets[i]);
        if (r.view().stageFinished() && i + 1 < bets.size()) {
            throw logic_error(
                "RoundNode::applyStageBets: betting round ended before all bets were applied"
            );
        }
    }
    return make_shared<RoundNode>(
        bet_size_rules_,
        std::move(r),
        std::move(cards),
        hands_deal_counter_,
        limit_chances
    );
}

shared_ptr<const RoundNode> RoundNode::skipDealHand(bool limit_chances) const {
    if (action_type_ != ActionType::DEAL_HAND) {
        throw logic_error("RoundNode::skipDealHand requires a hole-deal chance node");
    }
    const int n = round_.view().getNumberOfPlayers();
    if (hands_deal_counter_ < 0 || hands_deal_counter_ >= n) {
        throw logic_error("RoundNode::skipDealHand: no pending hole assignment");
    }
    Round r = round_;
    array<bool, 52> cards = available_cards_;
    return make_shared<RoundNode>(
        bet_size_rules_,
        std::move(r),
        std::move(cards),
        hands_deal_counter_ + 1,
        limit_chances
    );
}

void RoundNode::applyActionToRound(
    Round& update_round,
    array<bool, 52>& update_available_cards,
    ActionType action_type,
    int action_id
) const {
    if (
        !skip_legal_action_check_
        && ranges::find(legal_actions_, action_id) == legal_actions_.end()
    ) {
        if (action_type == ActionType::END) {
            throw logic_error("RoundNode::applyActionToRound: cannot apply action to end node");
        } else {
            throw logic_error(format(
                "RoundNode::applyActionToRound: action {} is not in legal actions "
                "(legal_actions_count={})",
                action_id,
                legal_actions_.size()
            ));
        }
    }

    switch (action_type) {
    case ActionType::DEAL_HAND:
        dealHand(update_round, update_available_cards, action_id);
        break;
    case ActionType::DEAL_FLOP:
        dealFlop(update_round, update_available_cards, action_id);
        break;
    case ActionType::DEAL_TURN:
        dealTurn(update_round, update_available_cards, action_id);
        break;
    case ActionType::DEAL_RIVER:
        dealRiver(update_round, update_available_cards, action_id);
        break;
    case ActionType::MAKE_BET:
        collectBet(update_round, action_id);
        break;
    default:
        throwWrongNodeTypeFnException("applyActionToRound");
        break;
    }

    if (update_round.view().getCurrentStage() == Stage::RIVER
        && update_round.view().stageFinished()) {
        update_round.view().advanceToShowdown();
    }
}


int RoundNode::getCurrentPlayer() const {
    if (node_type_ != Type::Decision) {
        throwWrongNodeTypeFnException("getCurrentPlayer");
    }
    return round_.view().getCurrentPlayerIdx();
}

int RoundNode::getNumPlayers() const {
    return round_.view().getNumberOfPlayers();
}


RoundInfoSet RoundNode::getCurrentPlayerInfoSet() const {
    auto& view = round_.view();
    return RoundInfoSet(
        view.getCurrentPlayerHand(),
        view.getCommunityCards(),
        view.getVoluntaryActionHistory()
    );
}

std::optional<RoundInfoSetView> RoundNode::getCurrentPlayerInfoSetView() const {
    return round_.getCurrentPlayerInfoSetView();
}

string RoundNode::getInfoSetKeyString() const {
    if (node_type_ != Type::Decision) {
        throwWrongNodeTypeFnException("getInfoSetKeyString");
    }
    std::optional<RoundInfoSetView> info_set_view = getCurrentPlayerInfoSetView();
    if (!info_set_view) {
        throw runtime_error("Info set view unavailable for current state");
    }
    return info_set_view->toJsonString();
}

size_t RoundNode::getInfoSetKeyInt() const {
    if (node_type_ != Type::Decision) {
        throwWrongNodeTypeFnException("getInfoSetKeyInt");
    }
    std::optional<RoundInfoSetView> info_set_view = getCurrentPlayerInfoSetView();
    if (!info_set_view) {
        throw runtime_error("Info set view unavailable for current state");
    }
    return static_cast<size_t>(InfoSetIdRep{}(*info_set_view));
}

const RoundView& RoundNode::getRoundView() const {
    return round_.view();
}

string RoundNode::toString() const {
    if (action_type_ == ActionType::DEAL_FLOP) {
        return "Dealing Flop";
    } else if (action_type_ == ActionType::DEAL_TURN) {
        return "Dealing Turn";
    } else if (action_type_ == ActionType::DEAL_RIVER) {
        return "Dealing River";
    }

    int player_dealing_hand = -1;
    if (action_type_ == ActionType::DEAL_HAND) {
        player_dealing_hand = getNextPlayerWithoutCards();
    }

    vector<string> player_strings;
    int n_players = round_.view().getNumberOfPlayers();
    vector<Hand> hands = round_.view().getHands();
    vector<int> stacks = round_.view().getPlayerStacks();
    for (int i = 0; i < n_players; i++) {
        string s;
        s += to_string(i) + ": ";

        Hand& hand = hands[i];
        if (hand[0] == Card::NOT_SET) {
            s += "--";
        } else {
            s += (
                Card::cardIndexToString(hand[0]) +
                Card::cardIndexToString(hand[1])
            );
        }

        // Add stack in BB rounded to 0.1
        double stack_bb = round(stacks[i] * 10.0 / BIG_BLIND_SIZE) / 10.0;
        std::ostringstream stack_ss;
        stack_ss << std::fixed << std::setprecision(1) << stack_bb;
        s += " (" + stack_ss.str() + ")";

        // Add current street bet in BB rounded to 0.1
        double street_bet_bb = round_.view().getPlayerBetBBCurrentStage(i);
        std::ostringstream bet_ss;
        bet_ss << std::fixed << std::setprecision(1) << street_bet_bb;
        s += " (" + bet_ss.str() + ")";

        if (action_type_ == ActionType::END) {
            double utility_bb = getTerminalUtilitiesBB()[i];
            std::ostringstream util_ss;
            util_ss << std::fixed << std::setprecision(1) << abs(utility_bb);
            s += " " + string(utility_bb >= 0 ? "+" : "-") + util_ss.str();
        } else if (i == player_dealing_hand) {
            s += " - dealing hand";
        } else if (i == round_.view().getCurrentPlayerIdx()) {
            s += " - decision";
        }

        player_strings.push_back(s);
    }

    string players_info;
    for (size_t i = 0; i < player_strings.size(); i++) {
        players_info += player_strings[i];
        if (i < player_strings.size() - 1) {
            players_info += "\n";
        }
    }

    string board_str = "Board: ";
    for (uint8_t card : round_.view().getCommunityCards()) {
        board_str += Card::cardIndexToString(static_cast<int>(card));
    }

    double pot_bb = round_.view().getTotalPotBB();
    std::ostringstream pot_ss;
    pot_ss << std::fixed << std::setprecision(1) << pot_bb;
    string pot_str = "Pot: " + pot_ss.str();

    return board_str + " " + pot_str + "\n" + players_info;
}

string RoundNode::actionToString(int action) const {
    if (action_type_ == ActionType::DEAL_FLOP) {
        int card0, card1, card2;
        card0 = action % 52;
        card1 = (action / 52) % 52;
        card2 = action / 52 / 52;
        return "Flop " + Card::cardIndexToString(card0)
            + Card::cardIndexToString(card1)
            + Card::cardIndexToString(card2);

    } else if (action_type_ == ActionType::DEAL_TURN) {
        return "Turn " + Card::cardIndexToString(action);

    } else if (action_type_ == ActionType::DEAL_RIVER) {
        return "River " + Card::cardIndexToString(action);

    } else if (action_type_ == ActionType::DEAL_HAND) {
        int card0, card1;
        card0 = action % 52;
        card1 = action / 52;
        return "Deal "
            + Card::cardIndexToString(card0)
            + Card::cardIndexToString(card1)
            + " to p"
            + to_string(getNextPlayerWithoutCards());
    } else if (action_type_ == ActionType::MAKE_BET) {
        const RoundView& round_view = round_.view();
        int bet_size = bet_size_rules_->getBetSize(action, round_view);
        if (bet_size == 0) {
            return "Check";
        }
        if (bet_size == -1) {
            return "Fold";
        }
        int to_call = round_view.getCurrentPlayerValueToCall();
        if (to_call > 0 && bet_size == to_call) {
            return "Call";
        }
        if (bet_size == round_view.getCurrentPlayerEffectiveStack()) {
            return "Allin";
        }
        double bet_bb = round(bet_size * 10.0 / BIG_BLIND_SIZE) / 10.0;
        std::ostringstream bet_ss;
        bet_ss << std::fixed << std::setprecision(1) << bet_bb;

        bool is_raise = round_view.currentPlayerFacingRaise();
        if (is_raise) {
            int min_raise = round_view.getCurrentPlayerMinRaisePutIn();
            if (bet_size == min_raise) {
                return "Min Raise" + bet_ss.str();
            } else {
                return "Raise " + bet_ss.str();
            }
        } else {
            return "Bet " + bet_ss.str();
        }
    }
    throwWrongNodeTypeFnException("actionToString");
}

BetType RoundNode::getActionBetType(int action) const {
    int bet_size = bet_size_rules_->getBetSize(action, round_.view());
    return round_.view().decideCurrentPlayerBetType(bet_size);
}

int RoundNode::getActionBetSize(int action) const {
    return bet_size_rules_->getBetSize(action, round_.view());
}

double RoundNode::getActionBetSizeInBB(int action) const {
    double bet_size = bet_size_rules_->getBetSize(action, round_.view());
    if (bet_size < 0) { return 0.0; }
    return bet_size / round_.view().getBigBlindValue();
}


void RoundNode::computeSingleLegalAction() {
    switch (action_type_) {
    case ActionType::DEAL_HAND:
        computeDealHandActions(true);
        break;
    case ActionType::DEAL_FLOP:
        computeDealFlopActions(true);
        break;
    case ActionType::DEAL_TURN:
        computeDealTurnActions(true);
        break;
    case ActionType::DEAL_RIVER:
        computeDealRiverActions(true);
        break;
    case ActionType::MAKE_BET:
        throw runtime_error("Cannot compute single legal action for make bet");
    case ActionType::END:
        break;
    }
}

void RoundNode::computeLegalActions() {
    switch (action_type_) {
    case ActionType::DEAL_HAND:
        computeDealHandActions();
        break;
    case ActionType::DEAL_FLOP:
        computeDealFlopActions();
        break;
    case ActionType::DEAL_TURN:
        computeDealTurnActions();
        break;
    case ActionType::DEAL_RIVER:
        computeDealRiverActions();
        break;
    case ActionType::MAKE_BET:
        computeBetActions();
        break;
    case ActionType::END:
        break;
    }
}

void RoundNode::computeChanceProbabilities() {
    if (legal_actions_.empty()) {
        chance_probabilities_.clear();
        return;
    }
    const double uniform_prob = 1.0 / static_cast<double>(legal_actions_.size());
    chance_probabilities_.assign(legal_actions_.size(), uniform_prob);
}

vector<double> RoundNode::computeAndReturnUtilities() const {
    if (node_type_ != Type::Terminal) {
        throw logic_error("RoundNode::computeAndReturnUtilities requires a terminal node");
    }
    return round_.view().getExpectedStackChipsChange();
}

vector<double> RoundNode::computeAndReturnUtilitiesBB() const {
    vector<double> utilities_chips = computeAndReturnUtilities();
    vector<double> utilities_bb;
    utilities_bb.reserve(utilities_chips.size());
    for (double chips : utilities_chips) {
        utilities_bb.push_back(round_.view().chipsToBB(chips));
    }
    return utilities_bb;
}

void RoundNode::computeAndStoreUtilities() {
    terminal_utilities_chips_ = computeAndReturnUtilities();
}

int RoundNode::getNextPlayerWithoutCards() const {
    const int n_players = round_.view().getNumberOfPlayers();
    if (hands_deal_counter_ < 0) {
        return 0;
    } else if (hands_deal_counter_ >= n_players) {
        return n_players;
    } else {
        return hands_deal_counter_;
    }
}

void RoundNode::dealHand(
    Round& update_round,
    array<bool, 52>& update_available_cards,
    int action_id
) const {
    int player_idx = getNextPlayerWithoutCards();
    if (player_idx == round_.view().getNumberOfPlayers()) {
        throw runtime_error(
            "Cannot deal a hand to a player."
            " All players already have their cards."
        );
    }

    uint8_t card_0 = action_id % 52;
    uint8_t card_1 = action_id / 52;
    Hand hand = { card_0, card_1 };
    update_round.view().dealPlayerHand(player_idx, hand);
    update_available_cards[card_0] = false;
    update_available_cards[card_1] = false;
}

void RoundNode::dealFlop(
    Round& update_round,
    array<bool, 52>& update_available_cards,
    int action_id
) const {
    int card_id = action_id;
    int card_0 = card_id % 52;
    card_id /= 52;
    int card_1 = card_id % 52;
    card_id /= 52;
    int card_2 = card_id % 52;

    update_round.view().advanceToFlop(card_0, card_1, card_2);
    update_available_cards[card_0] = false;
    update_available_cards[card_1] = false;
    update_available_cards[card_2] = false;
}

void RoundNode::dealTurn(
    Round& update_round,
    array<bool, 52>& update_available_cards,
    int action_id
) const {
    update_round.view().advanceToTurn(action_id);
    update_available_cards[action_id] = false;
}

void RoundNode::dealRiver(
    Round& update_round,
    array<bool, 52>& update_available_cards,
    int action_id
) const {
    update_round.view().advanceToRiver(action_id);
    update_available_cards[action_id] = false;
}

void RoundNode::collectBet(
    Round& update_round,
    int action_id
) const {
    int bet_size = bet_size_rules_->getBetSize(action_id, update_round.view());

    BetResult bet_result = update_round.view().collectBet(bet_size);

    if (bet_result.bet_type < 0) {
        throw runtime_error(
            "Illegal bet, code " + betTypeToString(bet_result.bet_type)
        );
    }
}


void RoundNode::computeDealHandActions(bool single_action) {
    for (int i = 0; i < 52; i++) {
        if (available_cards_[i]) { for (int j = i + 1; j < 52; j++) {
            if (available_cards_[j]) {
                legal_actions_.push_back(i * 52 + j);
                if (single_action) { return; }
            }
        }}
    }
}

void RoundNode::computeDealFlopActions(bool single_action) {
    for (int i = 0; i < 52; i++) {
        if (available_cards_[i]) { for (int j = i + 1; j < 52; j++) {
            if (available_cards_[j]) { for (int k = j + 1; k < 52; k++) {
                if (available_cards_[k]) {
                    legal_actions_.push_back(i * 52 * 52 + j * 52 + k);
                    if (single_action) { return; }
                }
            }}
        }}
    }
}

void RoundNode::computeDealTurnActions(bool single_action) {
    for (int i = 0; i < 52; i++) {
        if (available_cards_[i]) {
            legal_actions_.push_back(i);
            if (single_action) { return; }
        }
    }
}

void RoundNode::computeDealRiverActions(bool single_action) {
    computeDealTurnActions(single_action);
}


void RoundNode::computeBetActions() {
    legal_actions_ = bet_size_rules_->getLegalActions(round_.view());
}
