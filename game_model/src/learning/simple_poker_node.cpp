#include "learning/simple_poker_node.h"
#include "game_model/hand_data/stage.h"
#include "game_model/hand_data/bet_type.h"
#include "game_model/hand_data/card.h"
#include <algorithm>
#include <stdexcept>
#include <sstream>
#include <cmath>
#include <iomanip>
#include <format>


// computes integer representation of different bets 
vector<int> SimplePokerNode::simpleComputeBetActions(
    int player_stack, int big_blind, int to_call, int min_raise
) {
    vector<int> actions;
    // Always can check/fold
    actions.push_back(0);
    // Can call if there's something to call and player has enough chips
    if (to_call > 0 && player_stack >= to_call) {
        actions.push_back(-1);
    }
    // Can go all-in if player has chips
    if (player_stack > 0) {
        actions.push_back(-2);
    }
    // Can raise if player has enough chips for minimum raise
    if (player_stack >= min_raise) {
        // Generate raise amounts in big blind increments
        // Start from the minimum raise rounded up to the nearest big blind
        int current_raise = (min_raise / big_blind) * big_blind;
        if (current_raise < min_raise) {
            current_raise += big_blind;
        }
        
        // Strict inequality to avoid adding all-in as a raise option
        while (current_raise < player_stack) {
            int raise_in_bb = current_raise / big_blind;
            if (raise_in_bb > 0) {
                actions.push_back(raise_in_bb);
            }
            current_raise += big_blind;
        }
    }
    return actions;
}


vector<int> SimplePokerNode::shortComputeBetActions(
    int player_stack, int player_stage_bet,
    int big_blind, int to_call, int min_raise_to
) {
    vector<int> actions;
    actions.push_back(CHECKFOLD_ACTION_ID);
    if (to_call > 0 && (player_stack - player_stage_bet) >= to_call) {
        actions.push_back(CALL_ACTION_ID);
    }
    if (player_stack > 0) {
        actions.push_back(ALLIN_ACTION_ID);
    }

    // raise is call value times 3, rounded up to big blind
    int raise_in_bb = ceil((double) (to_call * 3) / big_blind);
    // Can raise if player has enough chips
    if (player_stack >= raise_in_bb * big_blind) {
        actions.push_back(raise_in_bb);
    }
    return actions;
}


SimplePokerNode::SimplePokerNode(
    const Round& round,
    Stage end_stage,
    array<bool, 52> available_cards,
    unordered_map<Stage, vector<int>> bet_history
) : 
    round_(round),
    end_stage_(end_stage),
    available_cards_(available_cards),
    bet_history_(bet_history),
    action_type_(ActionType::END),
    node_type_(Type::Terminal),
    utility_values_(round_.view().getNumberOfPlayers(), 0.0),
    chance_probabilities_({}),
    legal_actions_({})
{
    checkBlinds();
    computeNodeType();
    computeLegalActions();
    if (node_type_ == Type::Chance) {
        computeChanceProbabilities();
    }
    // compute utilities for all node types
    // to track the expected value dynamics
    // however, need to wait for hands to be dealt
    if (action_type_ != ActionType::DEAL_HAND) {
        computeUtilities();
    }
}

SimplePokerNode::SimplePokerNode(const SimplePokerNode& other) 
    : 
    round_(other.round_),
    end_stage_(other.end_stage_),
    available_cards_(other.available_cards_),
    bet_history_(other.bet_history_),
    action_type_(other.action_type_),
    node_type_(other.node_type_),
    utility_values_(other.utility_values_),
    chance_probabilities_(other.chance_probabilities_),
    legal_actions_(other.legal_actions_)
{
}

GameNode::Type SimplePokerNode::getType() const {
    return node_type_;
}

void SimplePokerNode::checkBlinds() {
    if (round_.view().needSmallBlind()) {
        BetResult res = round_.view().postSmallBlind();
        bet_history_[Stage::PREFLOP].push_back(res.bet_value);
    }
    if (round_.view().needBigBlind()) {
        BetResult res = round_.view().postBigBlind();
        bet_history_[Stage::PREFLOP].push_back(res.bet_value);
    }
}

void SimplePokerNode::computeNodeType() {
    // Check if hand is finished (terminal node)
    if (
        round_.view().roundFinished()
        // if end stage is intermediate, the following check 
        // is to avoid generating node for dealing end stage cards
        || (
            end_stage_ != Stage::SHOWDOWN &&
            round_.view().getCurrentStage() == (Stage) (end_stage_ - 1)
            && round_.view().stageFinished()
        )
        // stop the game on allin, set utilities to EV
        || round_.view().allActivePlayersAreAllin()
    ) {
        action_type_ = ActionType::END;
        node_type_ = Type::Terminal;
        return;
    }
    
    // If stage just finished and we need to advance to next stage with card dealing
    if (round_.view().stageFinished()) {
        node_type_ = Type::Chance;

        switch (round_.view().getCurrentStage()) {
            case Stage::PREFLOP:
                action_type_ = ActionType::DEAL_FLOP;
                break;
            case Stage::FLOP:
                action_type_ = ActionType::DEAL_TURN;
                break;
            case Stage::TURN:
                action_type_ = ActionType::DEAL_RIVER;
                break;
            // No more dealing, just showdown
            default:
                throw logic_error("Invalid stage for card dealing");
        }
        return;
    }
    
    // Check if we need to deal player hands at the beginning
    bool all_hands_dealt = round_.view().allHandsDealt();    
    if (!all_hands_dealt) {
        action_type_ = ActionType::DEAL_HAND;
        node_type_ = Type::Chance; // Need to deal player hands
        return;
    }
    
    // Otherwise it's a decision node
    action_type_ = ActionType::MAKE_BET;
    node_type_ = Type::Decision;
}


void SimplePokerNode::computeLegalActions() {
    switch (action_type_) {
        case ActionType::DEAL_HAND:
            computeHandActions();
            break;
        case ActionType::DEAL_FLOP:
            computeFlopActions();
            break;
        case ActionType::DEAL_TURN:
            computeTurnActions();
            break;
        case ActionType::DEAL_RIVER:
            computeRiverActions();
            break;
        case ActionType::MAKE_BET:
            computeBetActions();
            break;
        case ActionType::END:
            break;
    }
}


void SimplePokerNode::computeChanceProbabilities() {
    double uniform_prob = 1.0 / legal_actions_.size();
    chance_probabilities_.resize(legal_actions_.size(), uniform_prob);
}


void SimplePokerNode::computeUtilities() {   
    if (round_.view().getCurrentStage() == SHOWDOWN) {
        const vector<int>& player_stacks = round_.view().getPlayerStacks();
        const vector<int>& player_init_stacks = round_.view().getPlayerInitialStacks();
        for (size_t i = 0; i < player_stacks.size(); i++) {
            utility_values_[i] = player_stacks[i] - player_init_stacks[i];
        }
    } else {
        // return (EV - bets) for non-showdown utilities
        vector<double> ev = round_.view().getExpectedStack();
        vector<int> bets = round_.view().getPlayerBets();
        for (size_t i = 0; i < ev.size(); i++) {
            utility_values_[i] = ev[i] - bets[i];
        }
    }
}


const vector<double>& SimplePokerNode::getTerminalUtilities() const {
    return utility_values_;
}


const vector<double>& SimplePokerNode::getChanceProbabilities() const {
    return chance_probabilities_;
}


const vector<int>& SimplePokerNode::getLegalActions() const {
    return legal_actions_;
}


shared_ptr<const GameNode> SimplePokerNode::applyAction(int action) const {
    // Create a copy of this node
    Round update_round(round_);
    array<bool, 52> update_available_cards = available_cards_;
    unordered_map<Stage, vector<int>> update_bet_history = bet_history_;
    
    switch (action_type_) {
        case ActionType::DEAL_HAND:
            dealHand(update_round, update_available_cards, action);
            break;
        case ActionType::DEAL_FLOP:
            dealFlop(update_round, update_available_cards, action);
            break;
        case ActionType::DEAL_TURN:
            dealTurn(update_round, update_available_cards, action);
            break;
        case ActionType::DEAL_RIVER:
            dealRiver(update_round, update_available_cards, action);
            break;
        case ActionType::MAKE_BET:
            collectBet(update_round, update_bet_history, action);
            break;
        default:
            throwWrongNodeTypeFnException("applyAction");
            break;
    }

    if (update_round.view().getCurrentStage() == Stage::RIVER
        && update_round.view().stageFinished()) {
        update_round.view().advanceToShowdown();
    }

    if (update_round.view().roundFinished()) {
        update_round.view().distributeWinnings();
    }

    auto new_node = make_shared<SimplePokerNode>(
        update_round, end_stage_, update_available_cards, update_bet_history
    );
    return new_node;
}


int SimplePokerNode::getNextPlayerWithoutCards() const {
    int player_idx = 0;
    // skip players that already have their hands dealt
    while (
        round_.view().getPlayerHand(player_idx)[0] != -1
        && player_idx < round_.view().getNumberOfPlayers()
    ) {
        player_idx++;
    }
    return player_idx;
}


void SimplePokerNode::dealHand(
    Round& update_round, 
    array<bool, 52>& available_cards,
    int action_id
) const {
    int player_idx = getNextPlayerWithoutCards();
    if (player_idx == round_.view().getNumberOfPlayers()) {
        throw runtime_error(
            "Cannot deal a hand to a player."
            " All players already have their cards."
        );
    }

    Hand hand = { action_id % 52, action_id / 52};
    update_round.view().dealPlayerHand(player_idx, hand);
    available_cards[hand[0]] = false;  
    available_cards[hand[1]] = false;
}


void SimplePokerNode::dealFlop(
    Round& update_round, 
    array<bool, 52>& available_cards,
    int action_id
) const {
    int card_id = action_id;
    int card_0 = card_id % 52;
    card_id /= 52;
    int card_1 = card_id % 52;
    card_id /= 52;
    int card_2 = card_id % 52;

    update_round.view().advanceToFlop(card_0, card_1, card_2); 
    available_cards[card_0] = false; 
    available_cards[card_1] = false; 
    available_cards[card_2] = false;
}


void SimplePokerNode::dealTurn(
    Round& update_round, 
    array<bool, 52>& available_cards,
    int action_id
) const {
    update_round.view().advanceToTurn(action_id);
    available_cards[action_id] = false;
}


void SimplePokerNode::dealRiver(
    Round& update_round, 
    array<bool, 52>& available_cards,
    int action_id
) const {
    update_round.view().advanceToRiver(action_id);
    available_cards[action_id] = false;
}


void SimplePokerNode::collectBet(
    Round& update_round,
    unordered_map<Stage, vector<int>>& update_bet_history,
    int action_id
) const {
    int bet_size = 0;
    int value_to_call = update_round.view().getCurrentPlayerValueToCall();
    if (action_id == CHECKFOLD_ACTION_ID) {
        if (value_to_call == 0) {
            bet_size = 0;
        } else {
            bet_size = -1;
        }
    } else if (action_id == CALL_ACTION_ID) {
        bet_size = value_to_call;
    } else if (action_id == ALLIN_ACTION_ID) {
        bet_size = update_round.view().getCurrentPlayerStack();
    } else {  // non-specific value is treated as the number of big blinds
        bet_size = action_id * update_round.view().getBigBlindValue();
    }
    
    // get the stage before collecting the bet
    Stage stage = update_round.view().getCurrentStage();
    BetResult bet_result = update_round.view().collectBet(bet_size);

    if (bet_result.bet_type < 0) {
        throw runtime_error(
            "illegal bet, code " + to_string(bet_result.bet_type)
        );
    }
    
    update_bet_history[stage].push_back(bet_size);
}

int SimplePokerNode::getCurrentPlayer() const {
    if (node_type_ != Type::Decision) {
        throwWrongNodeTypeFnException("getCurrentPlayer");
    }
    return round_.view().getCurrentPlayerIdx();
}

string SimplePokerNode::getInfoSetKeyString() const {
    if (getType() != Type::Decision) {
        throwWrongNodeTypeFnException("getInfoSetKeyString");
    }
    
    string infoset = \
        getInitialConditionsInfoSet() + "|"
        + getHandInfoSet() + "|"
        + getBoardInfoset() + "|"
        + getBetsInfoset();

    return infoset;
}

size_t SimplePokerNode::getInfoSetKeyInt() const {
    return GameNode::getInfoSetKeyInt();
}

// Separate precomputation functions for different stages
void SimplePokerNode::computeHandActions() {
    legal_actions_.clear();
    // Action representation for the two hand or the three flop cards 
    // are the whole part and the remainders of division by 52
    // Available cards should be updated when the action is taken, not here
    // where all possible actions are generated
    // Generate all possible two-card combinations from available cards
    // Actions: 0 to (n choose 2) - 1 for hand combinations
    for (int i = 0; i < 52; i++) {
        if (available_cards_[i]) { for (int j = i + 1; j < 52; j++) {
            if (available_cards_[j]) {
                legal_actions_.push_back(i * 52 + j);
            }
        }}
    }
}


void SimplePokerNode::computeFlopActions() {
    legal_actions_.clear();
    // Generate all possible three-card combinations from available cards
    // Actions: 0 to (n choose 3) - 1 for flop combinations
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

void SimplePokerNode::computeTurnActions() {
    legal_actions_.clear();
    // Generate all available single cards for turn
    // Actions: card indices from available cards
    for (int i = 0; i < 52; i++) {
        if (available_cards_[i]) {
            legal_actions_.push_back(i);
        }
    }
}

void SimplePokerNode::computeRiverActions() {
    legal_actions_.clear();
    // Generate all available single cards for river
    // Actions: card indices from available cards
    for (int i = 0; i < 52; i++) {
        if (available_cards_[i]) {
            legal_actions_.push_back(i);
        }
    }
}


void SimplePokerNode::computeBetActions() {
    legal_actions_ = shortComputeBetActions(
        round_.view().getCurrentPlayerStack(),
        round_.view().getCurrentPlayerCurrentStageBet(),
        round_.view().getBigBlindValue(),
        round_.view().getValueToCall(),
        round_.view().getMinRaiseTo()
    );
}


string SimplePokerNode::getHandInfoSet() const {
    Hand current_player_hand = round_.view().getCurrentPlayerHand();
    return \
        "pos_" + to_string(round_.view().getCurrentPlayerIdx())
        + "h_" \
        + Card::cardIndexToString(current_player_hand[0])
        + Card::cardIndexToString(current_player_hand[1]);
}

string SimplePokerNode::getInitialConditionsInfoSet() const {
    string infoset = \
        "np_" + to_string(round_.view().getNumberOfPlayers())
        + "stack_";
        
    vector<int> starting_stacks = round_.view().getPlayerInitialStacks();
    for (size_t i = 0; i < starting_stacks.size(); i++) {
        infoset += (to_string(i) + "_" + to_string(starting_stacks[i]));
    }
    return infoset;
}

string SimplePokerNode::getBoardInfoset() const {
    vector<int> board = round_.view().getCommunityCards();
    stringstream board_ss;
    board_ss << "b_";
    for (int card : board) {
        board_ss << Card::cardIndexToString(card);
    }
    return board_ss.str();
}


string SimplePokerNode::getBetsInfoset() const {
    stringstream bets_ss;
    bets_ss << "bets_";

    int bb = round_.view().getBigBlindValue();
    
    for (Stage stage = Stage::PREFLOP; stage < Stage::SHOWDOWN; stage = (Stage) (stage + 1)) {
        if (!bet_history_.contains(stage)) { break; }

        const vector<int>& stage_bets = bet_history_.at(stage);
        if (stage_bets.size() == 0) { break; }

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
        
        for (size_t i = 0; i < stage_bets.size(); ++i) {
            if (stage_bets[i] == -1) {
                // handle fold
                bets_ss << -1;
            } else {
                // handle bet
                double bet_in_bb = ((double) stage_bets[i]) / bb;
                bet_in_bb = round(bet_in_bb * 2) / 2.0;  // round to 0.5 precision
                bets_ss << format("{:.1f}", bet_in_bb);
            }
            if (i < stage_bets.size() - 1) {
                bets_ss << ",";
            }
        }
        bets_ss << ";";
    }
    return bets_ss.str();
}

string SimplePokerNode::toString() const {
    if (action_type_ == ActionType::DEAL_FLOP) {
        return "Dealing Flop";
    } else if (action_type_ == ActionType::DEAL_TURN) {
        return "Dealing Turn";
    } else if (action_type_ == ActionType::DEAL_RIVER) {
        return "Dealing River";
    }

    int player_dealing_hand_ = -1;
    if (action_type_ == ActionType::DEAL_HAND) {
        player_dealing_hand_ = getNextPlayerWithoutCards();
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
            double utility = utility_values_[i];
            s = s + " " + (utility >= 0 ? "+" : "-");
            s += format("{:.2f}", abs(utility));
        } else if (i == player_dealing_hand_) {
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

    // Add board information
    string board_str = "Board: ";
    vector<int> board = round_.view().getCommunityCards();
    for (int card : board) {
        board_str += Card::cardIndexToString(card);
    }

    string result = board_str + "\n" + players_info;
    return result;
}


string SimplePokerNode::actionToString(int action) const {    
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
        if (action == CHECKFOLD_ACTION_ID) {
            if (round_.view().getCurrentPlayerValueToCall() == 0) {
                return "Check";
            } else {
                return "Fold";
            }
        } else if (action == CALL_ACTION_ID) {
            return "Call";
        } else if (action == ALLIN_ACTION_ID) {
            return "Allin";
        } else {      
            return "Bet " + to_string(action * round_.view().getBigBlindValue());
        }
    } 

    throwWrongNodeTypeFnException("actionToString");
}
