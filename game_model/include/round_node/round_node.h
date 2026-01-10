#pragma once

#include "abstract/nodes/GameNode.h"
#include "game_model/round_view/round.h"
#include "game_model/hand_data/stage.h"
#include <array>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

using namespace std;


struct NodeBetSizeRules {
    static constexpr int CHECK_FOLD_ACTION_ID = 0;
    static constexpr int CALL_ACTION_ID = 1;
    static constexpr int ALLIN_ACTION_ID = 2;
    static constexpr int RAISE_START_ACTION_ID = 3;

    vector<double> preflop_bet_sizes_bb;
    vector<double> flop_bet_sizes_p_pot;
    vector<double> turn_bet_sizes_p_pot;
    vector<double> river_bet_sizes_p_pot;
    double min_spr_for_allin;

    double getBetSize(int action_id, Stage stage, const RoundView& round_state) const;
    vector<int> getLegalActions(Stage stage, const RoundView& round_state) const;
    
    double getPreflopBetSize(int action_id, const RoundView& round_state) const;
    double getFlopBetSize(int action_id, const RoundView& round_state) const;
    double getTurnBetSize(int action_id, const RoundView& round_state) const;
    double getRiverBetSize(int action_id, const RoundView& round_state) const;

    vector<int> getPreflopLegalActions(const RoundView& round_state) const;
    vector<int> getFlopLegalActions(const RoundView& round_state) const;
    vector<int> getTurnLegalActions(const RoundView& round_state) const;
    vector<int> getRiverLegalActions(const RoundView& round_state) const;

private:
    int getPostFlopBetSize(
        int action_id,
        const RoundView& round_state,
        const vector<double>& bet_sizes_p_pot
    ) const;

    int getPreflopRaiseSize(int bet_id, const RoundView& round_state) const;
    
    int getPostFlopRaiseSize(
        int bet_id,
        const RoundView& round_state,
        const vector<double>& bet_sizes_p_pot
    ) const;


    vector<int> getPostFlopLegalActions(
        const RoundView& round_state,
        const vector<double>& bet_sizes_p_pot
    ) const;
    
    int getNonRaiseBetSize(int action_id, const RoundView& round_state) const;

    bool sprAllinLimitReached(int bet_size, const RoundView& round_state) const;
};


class PokerRoundNode : public GameNode {
public:
    PokerRoundNode(
        double starting_stack, int n_players,
        shared_ptr<NodeBetSizeRules> bet_size_rules
    );

    PokerRoundNode(
        shared_ptr<NodeBetSizeRules> bet_size_rules,
        Round&& round,
        array<bool, 52>&& available_cards,
        unordered_map<Stage, vector<int>>&& action_history
    );

    PokerRoundNode(const PokerRoundNode& other);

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
    enum class ActionType {
        DEAL_HAND,
        DEAL_FLOP,
        DEAL_TURN,
        DEAL_RIVER,
        MAKE_BET,
        END
    };

    static constexpr int SMALL_BLIND_SIZE = 100;
    static constexpr int BIG_BLIND_SIZE = 2 * SMALL_BLIND_SIZE;

    static constexpr std::array<bool, 52> ALL_TRUE = []() {
        std::array<bool, 52> arr{};
        arr.fill(true);
        return arr;
    }();

    shared_ptr<NodeBetSizeRules> bet_size_rules_;
    
    Round round_;
    array<bool, 52> available_cards_;
    unordered_map<Stage, vector<int>> action_history_;
    ActionType action_type_;

    Type node_type_;
    vector<double> terminal_utilities_;
    vector<double> chance_probabilities_;
    vector<int> legal_actions_;

    void postBlinds();
    void computeLegalActions();
    void computeChanceProbabilities();
    void computeUtilities();

    static Type getNodeType(const RoundView& round_view);
    static ActionType getActionType(const RoundView& round_view, Type node_type);

    static array<bool, 52> availableCardsFromRound(const RoundView& round_view);

    int getNextPlayerWithoutCards() const;

    void applyActionToRound(
        Round& update_round,
        array<bool, 52>& update_available_cards,
        unordered_map<Stage, vector<int>>& update_action_history,
        ActionType action_type,
        int action_id
    ) const;

    void dealHand(
        Round& update_round,
        array<bool, 52>& update_available_cards,
        int action_id
    ) const;

    void dealFlop(
        Round& update_round,
        array<bool, 52>& update_available_cards,
        int action_id
    ) const;

    void dealTurn(
        Round& update_round,
        array<bool, 52>& update_available_cards,
        int action_id
    ) const;

    void dealRiver(
        Round& update_round,
        array<bool, 52>& update_available_cards,
        int action_id
    ) const;

    void collectBet(
        Round& update_round,
        unordered_map<Stage, vector<int>>& update_action_history,
        int action_id
    ) const;

    void computeDealHandActions();
    void computeDealFlopActions();
    void computeDealTurnActions();
    void computeDealRiverActions();
    void computeBetActions();

    string getInitialConditionsInfoSet() const;
    string getHandInfoSet() const;
    string getBoardInfoset() const;
    string getBetsInfoset() const;
    int getBetAmountForAction(
        int action_id,
        const RoundView& round_state,
        int current_stage_bet
    ) const;
};
