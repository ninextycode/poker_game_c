#pragma once

#include "abstract/nodes/GameNode.h"
#include "game_model/hand_data/HandData.h"
#include <array>
#include <memory>

using namespace std;


enum class ActionType {
    DEAL_HAND,
    DEAL_FLOP,
    DEAL_TURN,
    DEAL_RIVER,
    MAKE_BET,
    END
};


class SimplePokerNode : public GameNode {
public:
    // computes integer representation of different bets 
    // 0 - check/fold 
    // -1 - call
    // -2 - all-in
    // x > 0 - raise to x bb
    static vector<int> simpleComputeBetActions(
        int player_stack, int big_blind, int to_call, int min_raise
    );

    // only possible raise is 3x to_call
    static vector<int> shortComputeBetActions(
        int player_stack, int player_stage_bet,
        int big_blind, int to_call, int min_raise_to
    );
    
    // Constructor for initial game state
    SimplePokerNode(
        const HandData& hand_data,
        Stage end_stage = SHOWDOWN,
        array<bool, 52> available_cards = all_true,
        unordered_map<Stage, vector<int>> bet_history = unordered_map<Stage, vector<int>>()
    );
    
    // Copy constructor
    SimplePokerNode(const SimplePokerNode& other);
    
    virtual ~SimplePokerNode() = default;

    // GameNode interface implementation
    Type getType() const override;
    
    const vector<double>& getTerminalUtilities() const override;
    const vector<double>& getChanceProbabilities() const override;
    const vector<int>& getLegalActions() const override;

    shared_ptr<const GameNode> applyAction(int action) const override;
    
    int getCurrentPlayer() const override;
    string getInfoSetKeyString() const override;
    size_t getInfoSetKeyInt() const override;

    string toString() const override;
    string actionToString(int action) const override;
private:
    static constexpr int CHECKFOLD_ACTION_ID = 0;
    static constexpr int CALL_ACTION_ID = -1; 
    static constexpr int ALLIN_ACTION_ID = -2;

    static constexpr std::array<bool, 52> all_true = []() {
        std::array<bool, 52> arr{};
        arr.fill(true);
        return arr;
    }();

    HandData hand_data_;
    Stage end_stage_;
    array<bool, 52> available_cards_; // true if card is available, false if already used
    unordered_map<Stage, vector<int>> bet_history_;
    ActionType action_type_;
    Type node_type_;
    vector<double> utility_values_; // For terminal nodes
    vector<double> chance_probabilities_; // For chance nodes
    vector<int> legal_actions_; // For decision/chance nodes

    void checkBlinds();
    void computeNodeType();
    void computeLegalActions();
    void computeHandActions();
    void computeFlopActions();
    void computeTurnActions();
    void computeRiverActions();
    void computeBetActions();
    void computeUtilities();
    
    void computeChanceProbabilities();
    
    int getNextPlayerWithoutCards() const;

    void dealHand(
        HandData& update_hand_data, 
        array<bool, 52>& update_available_cards,
        int action_id
    ) const;

    void dealFlop(
        HandData& update_hand_data, 
        array<bool, 52>& update_available_cards,
        int action_id
    ) const;

    void dealTurn(
        HandData& update_hand_data, 
        array<bool, 52>& update_available_cards,
        int action_id
    ) const;

    void dealRiver(
        HandData& update_hand_data, 
        array<bool, 52>& update_available_cards,
        int action_id
    ) const;

    void collectBet(
        HandData& update_hand_data,
        unordered_map<Stage, vector<int>>& update_bet_history,
        int action_id
    ) const;

    string getInitialConditionsInfoSet() const;
    string getHandInfoSet() const;
    string getBoardInfoset() const;
    string getBetsInfoset() const;
};