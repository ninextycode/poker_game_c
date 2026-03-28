#include "solver/old/kuhn_node.h"
#include <sstream>

KuhnGameNode::KuhnGameNode(const KuhnRoundData& round_data)
    : round_data_(round_data) {

    if (round_data_.roundFinished()) {
        type_ = Type::Terminal;
        computeTerminalUtilities();
    } else if (!round_data_.allCardsDealt()) {
        // If not all cards are dealt, it's a chance node
        type_ = Type::Chance;
        computeChanceProbabilities();
        computeChanceLegalActions();
    } else {
        // If cards are dealt but round not finished, it's a decision node
        type_ = Type::Decision;
        computeDecisionLegalActions();
    }
}

GameNode::Type KuhnGameNode::getType() const {
    return type_;
}

const vector<double>& KuhnGameNode::getTerminalUtilities() const {
    return terminal_utilities_;
}

const vector<double>& KuhnGameNode::getChanceProbabilities() const {
    return chance_probabilities_;
}

const vector<int>& KuhnGameNode::getLegalActions() const {
    return legal_actions_;
}

shared_ptr<const GameNode> KuhnGameNode::applyAction(int action) const {
    KuhnRoundData new_round_data(round_data_);
    
    if (getType() == Type::Chance) {
        applyChanceAction(new_round_data, action);
    } else if (getType() == Type::Decision) {
        applyDecisionAction(new_round_data, action);
    }
    
    return make_shared<KuhnGameNode>(new_round_data);
}

void KuhnGameNode::applyChanceAction(
    KuhnRoundData& new_round_data, int action
) const {
    // Deal cards in order: player 0, player 1
    if (!round_data_.isCardDealt(0)) {
        new_round_data.dealPlayerCard(0, action);
    } else {
        new_round_data.dealPlayerCard(1, action);
        // Start the round after all cards are dealt
        new_round_data.postBlinds();
    }
}

void KuhnGameNode::applyDecisionAction(
    KuhnRoundData& new_round_data, int action
) const {
    new_round_data.makeBet(action);
}

int KuhnGameNode::getCurrentPlayer() const {
    switch (getType()) {
    case Type::Terminal:
        return -2;
    case Type::Chance:
        return -1;  
    default:  // case Type::Decision: 
        return round_data_.getCurrentPlayer();
    }
}

string KuhnGameNode::getInfoSetKeyString() const {
    stringstream ss;
    int player = getCurrentPlayer();
    // Include current player
    ss << "p" << player;
    
    // Include player's own card
    ss << "_c" << round_data_.getCurrentPlayerCard();
    
    ss << "_h";
    // Include betting history
    const vector<int>& history = round_data_.getBettingHistory();
    for (int action : history) {
        ss << action;
    }
    
    return ss.str();
}

size_t KuhnGameNode::getInfoSetKeyInt() const {
    // infoset includes a single card and at most three actions 
    // all take 3 possible values 
    size_t infoset_key = 0;
    
    int card = round_data_.getCurrentPlayerCard();
    infoset_key += card;

    const vector<int>& history = round_data_.getBettingHistory();
    for (int action : history) {
        infoset_key *= 3;
        // make action -1 into 2 to keep values non-negative
        infoset_key += ((action + 3) % 3); 
    }
    return infoset_key;
}


void KuhnGameNode::computeTerminalUtilities() {
    const auto& stacks = round_data_.getFinalStacks();
    // Utilities are relative to starting stacks (2 each)
    terminal_utilities_  = {stacks[0] - 2.0, stacks[1] - 2.0};
}

void KuhnGameNode::computeChanceProbabilities() {
    if (!round_data_.isCardDealt(1)) {
        if (!round_data_.isCardDealt(0)) {
            // No cards dealt - equal probability for each card (0, 1, 2 in Kuhn poker)
            chance_probabilities_ = {1/3.0, 1/3.0, 1/3.0};
        } else {
            // First cards dealt - equal probability for the 2 remaining cards
            chance_probabilities_ = {1/2.0, 1/2.0};
        }
    }
}

void KuhnGameNode::computeChanceLegalActions() {
    legal_actions_ = {0, 1, 2};
    int player_0_card = round_data_.getPlayerCard(0);
    if (player_0_card != -1) {
        legal_actions_.erase(legal_actions_.begin() + player_0_card);
    }
}


void KuhnGameNode::computeDecisionLegalActions() {
    // Standard poker actions: fold (-1), check/call (0), bet (1)#
    int bet_to_match = round_data_.getCurrentBetToMatch();
    if (bet_to_match == -1 || bet_to_match == 0) {  // no bets yet or a single check
        legal_actions_ = {0, 1};
    } else {
        legal_actions_ = {-1, 1}; // add an option to fold, remove an option to check
    }
}
