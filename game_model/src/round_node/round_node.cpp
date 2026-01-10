#include "round_node/round_node.h"
#include "abstract/nodes/GameNode.h"
#include "game_model/hand_data/card.h"
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <utility>



double NodeBetSizeRules::getBetSize(
    int action_id, Stage stage, const RoundView& round_view
) const {
    switch (stage) {
    case Stage::PREFLOP:
        return getPreflopBetSize(action_id, round_view);
    case Stage::FLOP:
        return getFlopBetSize(action_id, round_view);
    case Stage::TURN:
        return getTurnBetSize(action_id, round_view);
    case Stage::RIVER:
        return getRiverBetSize(action_id, round_view);
    default:
        throw logic_error("Invalid stage for bet sizes");
    }
}

vector<int> NodeBetSizeRules::getLegalActions(
    Stage stage, const RoundView& round_view
) const {
    switch (stage) {
    case Stage::PREFLOP:
        return getPreflopLegalActions(round_view);
    case Stage::FLOP:
        return getPostFlopLegalActions(round_view, flop_bet_sizes_p_pot);
    case Stage::TURN:
        return getPostFlopLegalActions(round_view, turn_bet_sizes_p_pot);
    case Stage::RIVER:
        return getPostFlopLegalActions(round_view, river_bet_sizes_p_pot);
    default:
        throw logic_error("Invalid stage for legal actions");
    }
}

double NodeBetSizeRules::getPreflopBetSize(
    int action_id, const RoundView& round_view
) const {
    if (action_id < RAISE_START_ACTION_ID) {
        return getNonRaiseBetSize(action_id, round_view);
    } else {
        int bet_id = action_id - RAISE_START_ACTION_ID;
        return getPreflopRaiseSize(bet_id, round_view);
    }
}

int NodeBetSizeRules::getPreflopRaiseSize(
    int bet_id,
    const RoundView& round_view
) const {
    int pot = round_view.getTotalPot();
    int bet_size = int(round(preflop_bet_sizes_bb[bet_id] * pot * round_view.getBigBlindValue()));
    if (sprAllinLimitReached(bet_size, round_view)) {
        return round_view.getCurrentPlayerEffectiveStack();
    }
    return bet_size;
}

double NodeBetSizeRules::getFlopBetSize(
    int action_id, const RoundView& round_view
) const {
    return getPostFlopBetSize(
        action_id, round_view,
        flop_bet_sizes_p_pot
    );
}

double NodeBetSizeRules::getTurnBetSize(
    int action_id, const RoundView& round_view
) const {
    return getPostFlopBetSize(
        action_id, round_view,
        turn_bet_sizes_p_pot
    );
}

double NodeBetSizeRules::getRiverBetSize(
    int action_id, const RoundView& round_view
) const {
    return getPostFlopBetSize(
        action_id, round_view,
        river_bet_sizes_p_pot
    );
}

int NodeBetSizeRules::getNonRaiseBetSize(
    int action_id,
    const RoundView& round_view
) const {
    int bet_to_call = round_view.getCurrentPlayerValueToCall();
    int effective_stack = round_view.getCurrentPlayerEffectiveStack();
    if (action_id == CHECK_FOLD_ACTION_ID) {
        if (bet_to_call == 0) {
            return 0;
        } else {
            return -1;
        }
    }

    if (action_id == CALL_ACTION_ID) {
        return bet_to_call;
    }
    if (action_id == ALLIN_ACTION_ID) {
        return effective_stack;
    }

    throw out_of_range("Invalid non-raise bet action id");
}

int NodeBetSizeRules::getPostFlopBetSize(
    int action_id,
    const RoundView& round_view,
    const vector<double>& bet_sizes_p_pot
) const {
    if (action_id < RAISE_START_ACTION_ID) {
        return getNonRaiseBetSize(action_id, round_view);
    } else {
        int bet_id = action_id - RAISE_START_ACTION_ID;
        return getPostFlopRaiseSize(bet_id, round_view, bet_sizes_p_pot);
    }
}

int NodeBetSizeRules::getPostFlopRaiseSize(
    int bet_id,
    const RoundView& round_view,
    const vector<double>& bet_sizes_p_pot
) const {
    int pot = round_view.getTotalPot();
    int bet_size = int(round(bet_sizes_p_pot[bet_id] * pot));
    if (sprAllinLimitReached(bet_size, round_view)) {
        return round_view.getCurrentPlayerStack();
    }
    return bet_size;
}

bool NodeBetSizeRules::sprAllinLimitReached(
    int bet_size, const RoundView& round_view
) const {
    int effective_stack = round_view.getCurrentPlayerEffectiveStack();
    if (effective_stack <= bet_size) { return true; }

    int pot = round_view.getTotalPot();
    int bet_to_call = round_view.getCurrentPlayerValueToCall();
    int stack_after_bet = effective_stack - bet_size;
    int pot_after_bet_called = pot + bet_size + (bet_size - bet_to_call);
    double spr_after_bet_called = double(stack_after_bet) / pot_after_bet_called;
    return spr_after_bet_called <= min_spr_for_allin;
}


vector<int> NodeBetSizeRules::getPreflopLegalActions(
    const RoundView& round_view
) const {
    vector<int> legal_actions;
    legal_actions.push_back(CHECK_FOLD_ACTION_ID);
    legal_actions.push_back(CALL_ACTION_ID);

    if (round_view.onlyCallOrFold()) { return legal_actions; }

    legal_actions.push_back(ALLIN_ACTION_ID);

    for (int bet_id = 0; bet_id < preflop_bet_sizes_bb.size(); bet_id++) {
        int bet_size = getPreflopRaiseSize(bet_id, round_view);
        if (sprAllinLimitReached(bet_size, round_view)) {
            break;
        }
        int action_id = RAISE_START_ACTION_ID + bet_id;
        legal_actions.push_back(action_id);
    }
    return legal_actions;
}

vector<int> NodeBetSizeRules::getFlopLegalActions(
    const RoundView& round_view
) const {
    return getPostFlopLegalActions(round_view, flop_bet_sizes_p_pot);
}

vector<int> NodeBetSizeRules::getTurnLegalActions(
    const RoundView& round_view
) const {
    return getPostFlopLegalActions(round_view, turn_bet_sizes_p_pot);
}

vector<int> NodeBetSizeRules::getRiverLegalActions(
    const RoundView& round_view
) const {
    return getPostFlopLegalActions(round_view, river_bet_sizes_p_pot);
}

vector<int> NodeBetSizeRules::getPostFlopLegalActions(
    const RoundView& round_view,
    const vector<double>& bet_sizes_p_pot
) const {
    vector<int> legal_actions;
    legal_actions.push_back(CHECK_FOLD_ACTION_ID);
    legal_actions.push_back(CALL_ACTION_ID);

    if (round_view.onlyCallOrFold()) { return legal_actions; }

    legal_actions.push_back(ALLIN_ACTION_ID);

    for (int bet_id = 0; bet_id < bet_sizes_p_pot.size(); bet_id++) {
        int bet_size = getPostFlopRaiseSize(bet_id, round_view, bet_sizes_p_pot);
        if (sprAllinLimitReached(bet_size, round_view)) {
            break;
        }
        int action_id = RAISE_START_ACTION_ID + bet_id;
        legal_actions.push_back(action_id);
    }
    return legal_actions;
}


array<bool, 52> PokerRoundNode::availableCardsFromRound(const RoundView& round_view) {
    vector<Hand> hands = round_view.getHands();
    array<bool, 52> available_cards{};
    available_cards.fill(true);
    for (const Hand& hand : hands) {
        if (hand[0] >= 0) {
            available_cards[hand[0]] = false;
        }
        if (hand[1] >= 0) {
            available_cards[hand[1]] = false;
        }
    }

    vector<int> board = round_view.getCommunityCards();
    for (int card : board) {
        if (card >= 0) {
            available_cards[card] = false;
        }
    }
    return available_cards;
}


GameNode::Type PokerRoundNode::getNodeType(const RoundView& round_view) {
    if (round_view.roundFinished()) {
        return Type::Terminal;
    }

    if (round_view.stageFinished()) {
        return Type::Chance;
    }

    if (!round_view.allHandsDealt()) {
        return Type::Chance;
    }

    return Type::Decision;
}

PokerRoundNode::ActionType PokerRoundNode::getActionType(
    const RoundView& round_view, GameNode::Type node_type) {
    if (node_type == Type::Decision) {
        return ActionType::MAKE_BET;
    }

    if (node_type == Type::Chance) {
        if (round_view.allHandsDealt()) {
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




PokerRoundNode::PokerRoundNode(
    double starting_stack, int n_players,
    shared_ptr<NodeBetSizeRules> bet_size_rules
):
    bet_size_rules_(std::move(bet_size_rules)),

    round_(
        Round(
            vector<int>(n_players, round(starting_stack * BIG_BLIND_SIZE)),
            SMALL_BLIND_SIZE, BIG_BLIND_SIZE
        )
    ),
    available_cards_(ALL_TRUE),
    action_history_(),
    action_type_(ActionType::DEAL_HAND),
    node_type_(Type::Chance),  // first action is to distribute hands
    terminal_utilities_(
        vector<double>(round_.view().getNumberOfPlayers(), 0.0)
    ),
    chance_probabilities_(),
    legal_actions_({})
{
    postBlinds();
    
    computeDealHandActions();
    computeChanceProbabilities();
}



PokerRoundNode::PokerRoundNode(
    shared_ptr<NodeBetSizeRules> bet_size_rules,
    Round&& round,
    array<bool, 52>&& available_cards,
    unordered_map<Stage, vector<int>>&& action_history
):
    bet_size_rules_(bet_size_rules),
    round_(std::move(round)),
    available_cards_(std::move(available_cards)),
    action_history_(std::move(action_history)),
    action_type_(ActionType::END),
    node_type_(Type::Terminal),
    terminal_utilities_({}),
    chance_probabilities_({}),
    legal_actions_({})
{

    node_type_ = getNodeType(round_.view());
    action_type_ = getActionType(round_.view(), node_type_);

    computeLegalActions();

    if (node_type_ == Type::Chance) {
        computeChanceProbabilities();
    }
    if (node_type_ == Type::Terminal) {
        computeUtilities();
    }
}

PokerRoundNode::PokerRoundNode(
    const PokerRoundNode& other
):
    bet_size_rules_(other.bet_size_rules_),
    round_(other.round_),
    available_cards_(other.available_cards_),
    action_history_(other.action_history_),
    action_type_(other.action_type_),
    node_type_(other.node_type_),
    terminal_utilities_(other.terminal_utilities_),
    chance_probabilities_(other.chance_probabilities_),
    legal_actions_(other.legal_actions_) {
}

GameNode::Type PokerRoundNode::getType() const {
    return node_type_;
}

const vector<double>& PokerRoundNode::getTerminalUtilities() const {
    return terminal_utilities_;
}

const vector<double>& PokerRoundNode::getChanceProbabilities() const {
    return chance_probabilities_;
}

const vector<int>& PokerRoundNode::getLegalActions() const {
    return legal_actions_;
}


shared_ptr<const GameNode> PokerRoundNode::applyAction(int action) const {
    Round updated_round = round_;
    array<bool, 52> updated_available_cards = available_cards_;
    unordered_map<Stage, vector<int>> updated_action_history = action_history_;
    applyActionToRound(
        updated_round,
        updated_available_cards,
        updated_action_history,
        action_type_,
        action
    );

    return make_shared<PokerRoundNode>(
        bet_size_rules_,
        std::move(updated_round),
        std::move(updated_available_cards),
        std::move(updated_action_history)
    );
}

void PokerRoundNode::applyActionToRound(
    Round& update_round,
    array<bool, 52>& update_available_cards,
    unordered_map<Stage, vector<int>>& update_action_history,
    ActionType action_type,
    int action_id
) const {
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
        collectBet(update_round, update_action_history, action_id);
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


int PokerRoundNode::getCurrentPlayer() const {
    if (node_type_ != Type::Decision) {
        throwWrongNodeTypeFnException("getCurrentPlayer");
    }
    return round_.view().getCurrentPlayerIdx();
}

string PokerRoundNode::getInfoSetKeyString() const {
    if (node_type_ != Type::Decision) {
        throwWrongNodeTypeFnException("getInfoSetKeyString");
    }

    return (
        getInitialConditionsInfoSet() + "|"
        + getHandInfoSet() + "|"
        + getBoardInfoset() + "|"
        + getBetsInfoset()
    );
}

size_t PokerRoundNode::getInfoSetKeyInt() const {
    return GameNode::getInfoSetKeyInt();
}

string PokerRoundNode::toString() const {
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
    for (int i = 0; i < n_players; i++) {
        string s;
        s += to_string(i) + ": ";

        Hand& hand = hands[i];
        if (hand[0] == -1) {
            s += "--";
        } else {
            s += (
                Card::cardIndexToString(hand[0]) +
                Card::cardIndexToString(hand[1])
            );
        }

        if (action_type_ == ActionType::END) {
            double utility = terminal_utilities_[i];
            s = s + " " + (utility >= 0 ? "+" : "-");
            s += to_string(abs(utility));
        } else if (i == player_dealing_hand) {
            s += " - dealing hand";
        } else if (i == round_.view().getCurrentPlayerIdx()) {
            s += " - making decision";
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
    vector<int> board = round_.view().getCommunityCards();
    for (int card : board) {
        board_str += Card::cardIndexToString(card);
    }

    return board_str + "\n" + players_info;
}

string PokerRoundNode::actionToString(int action) const {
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
        if (action == NodeBetSizeRules::CHECK_FOLD_ACTION_ID) {
            if (round_.view().getCurrentPlayerValueToCall() == 0) {
                return "Check";
            }
            return "Fold";
        }
        if (action == NodeBetSizeRules::CALL_ACTION_ID) {
            return "Call";
        }
        if (action == NodeBetSizeRules::ALLIN_ACTION_ID) {
            return "Allin";
        }
        int current_stage_bet = round_.view().getCurrentPlayerCurrentStageBet();
    int bet_size = getBetAmountForAction(action, round_.view(), current_stage_bet);
        return "Bet " + to_string(bet_size);
    }

    throwWrongNodeTypeFnException("actionToString");
}

void PokerRoundNode::postBlinds() {
    round_.view().postSmallBlind();
    round_.view().postBigBlind();
}


void PokerRoundNode::computeLegalActions() {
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

void PokerRoundNode::computeChanceProbabilities() {
    if (legal_actions_.empty()) {
        chance_probabilities_.clear();
        return;
    }
    double uniform_prob = 1.0 / legal_actions_.size();
    chance_probabilities_.assign(legal_actions_.size(), uniform_prob);
}

void PokerRoundNode::computeUtilities() {
    terminal_utilities_ = round_.view().getExpectedStack();
}

int PokerRoundNode::getNextPlayerWithoutCards() const {
    int player_idx = 0;
    while (
        player_idx < round_.view().getNumberOfPlayers()
        && round_.view().getPlayerHand(player_idx)[0] != -1
    ) {
        player_idx++;
    }
    return player_idx;
}

void PokerRoundNode::dealHand(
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

    Hand hand = { action_id % 52, action_id / 52 };
    update_round.view().dealPlayerHand(player_idx, hand);
    update_available_cards[hand[0]] = false;
    update_available_cards[hand[1]] = false;
}

void PokerRoundNode::dealFlop(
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

void PokerRoundNode::dealTurn(
    Round& update_round,
    array<bool, 52>& update_available_cards,
    int action_id
) const {
    update_round.view().advanceToTurn(action_id);
    update_available_cards[action_id] = false;
}

void PokerRoundNode::dealRiver(
    Round& update_round,
    array<bool, 52>& update_available_cards,
    int action_id
) const {
    update_round.view().advanceToRiver(action_id);
    update_available_cards[action_id] = false;
}

void PokerRoundNode::collectBet(
    Round& update_round,
    unordered_map<Stage, vector<int>>& update_action_history,
    int action_id
) const {
    int current_stage_bet = update_round.view().getCurrentPlayerCurrentStageBet();
    Stage stage = update_round.view().getCurrentStage();
    int bet_size = getBetAmountForAction(action_id, update_round.view(), current_stage_bet);

    BetResult bet_result = update_round.view().collectBet(bet_size);

    if (bet_result.bet_type < 0) {
        throw runtime_error(
            "Illegal bet, code " + to_string(bet_result.bet_type)
        );
    }

    update_action_history[stage].push_back(action_id);
}


int PokerRoundNode::getBetAmountForAction(
    int action_id,
    const RoundView& round_view,
    int current_stage_bet
) const {
    Stage stage = round_state.getCurrentStage();
    int bet_size = 0;
    switch (stage) {
    case Stage::PREFLOP:
        bet_size = bet_size_rules_->getPreflopBetSize(action_id, round_state);
        if (action_id >= NodeBetSizeRules::RAISE_START_ACTION_ID) {
            bet_size -= current_stage_bet;
        }
        break;
    case Stage::FLOP:
        bet_size = bet_size_rules_->getFlopBetSize(action_id, round_state);
        break;
    case Stage::TURN:
        bet_size = bet_size_rules_->getTurnBetSize(action_id, round_state);
        break;
    case Stage::RIVER:
        bet_size = bet_size_rules_->getRiverBetSize(action_id, round_state);
        break;
    default:
        throw logic_error("Invalid stage for bet sizes");
    }

    return bet_size;
}

void PokerRoundNode::computeDealHandActions() {
    for (int i = 0; i < 52; i++) {
        if (available_cards_[i]) { for (int j = i + 1; j < 52; j++) {
            if (available_cards_[j]) {
                legal_actions_.push_back(i * 52 + j);
            }
        }}
    }
}

void PokerRoundNode::computeDealFlopActions() {
    for (int i = 0; i < 52; i++) {
        if (available_cards_[i]) { for (int j = i + 1; j < 52; j++) {
            if (available_cards_[j]) { for (int k = j + 1; k < 52; k++) {
                if (available_cards_[k]) {
                    legal_actions_.push_back(i * 52 * 52 + j * 52 + k);
                }
            }}
        }}
    }
}

void PokerRoundNode::computeDealTurnActions() {
    for (int i = 0; i < 52; i++) {
        if (available_cards_[i]) {
            legal_actions_.push_back(i);
        }
    }
}

void PokerRoundNode::computeDealRiverActions() {
    computeDealTurnActions();
}


void PokerRoundNode::computeBetActions() {
    Stage stage = round_.view().getCurrentStage();
    legal_actions_ = bet_size_rules_->getLegalActions(stage, round_.view());
}

string PokerRoundNode::getInitialConditionsInfoSet() const {
    string infoset = "np_" + to_string(round_.view().getNumberOfPlayers()) + "stack_";
    vector<int> starting_stacks = round_.view().getPlayerInitialStacks();
    for (size_t i = 0; i < starting_stacks.size(); i++) {
        infoset += (to_string(i) + "_" + to_string(starting_stacks[i]));
    }
    return infoset;
}

string PokerRoundNode::getHandInfoSet() const {
    Hand current_player_hand = round_.view().getCurrentPlayerHand();
    return "pos_" + to_string(round_.view().getCurrentPlayerIdx())
        + "h_"
        + Card::cardIndexToString(current_player_hand[0])
        + Card::cardIndexToString(current_player_hand[1]);
}

string PokerRoundNode::getBoardInfoset() const {
    vector<int> board = round_.view().getCommunityCards();
    stringstream board_ss;
    board_ss << "b_";
    for (int card : board) {
        board_ss << Card::cardIndexToString(card);
    }
    return board_ss.str();
}

string PokerRoundNode::getBetsInfoset() const {
    stringstream bets_ss;
    bets_ss << "bets_";
    for (Stage stage = Stage::PREFLOP; stage < Stage::SHOWDOWN; stage = (Stage) (stage + 1)) {
        if (!action_history_.contains(stage)) {
            break;
        }
        const vector<int>& stage_actions = action_history_.at(stage);
        if (stage_actions.empty()) {
            break;
        }

        switch (stage) {
        case Stage::PREFLOP:
            bets_ss << "pf_";
            break;
        case Stage::FLOP:
            bets_ss << "f_";
            break;
        case Stage::TURN:
            bets_ss << "t_";
            break;
        case Stage::RIVER:
            bets_ss << "r_";
            break;
        default:
            break;
        }

        for (size_t i = 0; i < stage_actions.size(); ++i) {
            bets_ss << stage_actions[i];
            if (i < stage_actions.size() - 1) {
                bets_ss << ",";
            }
        }
        bets_ss << ";";
    }
    return bets_ss.str();
}
