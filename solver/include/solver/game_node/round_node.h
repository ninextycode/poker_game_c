#pragma once

#include "abstract/nodes/game_node.h"
#include "hand_data/bet_type.h"
#include "round_view/round.h"
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "round_view/round_infoset.h"

using namespace std;

class ActionIdAsChipsMapper;
class RoundNode : public TypedGameNode<RoundNode> {
public:
    static constexpr int SMALL_BLIND_SIZE = 500;
    static constexpr int BIG_BLIND_SIZE = 2 * SMALL_BLIND_SIZE;

    enum class ActionType {
        DEAL_HAND,
        DEAL_FLOP,
        DEAL_TURN,
        DEAL_RIVER,
        MAKE_BET,
        END
    };

    RoundNode(
        double starting_stack, int n_players,
        shared_ptr<ActionIdAsChipsMapper> bet_size_rules
    );

    RoundNode(
        shared_ptr<ActionIdAsChipsMapper> bet_size_rules,
        Round&& round,
        array<bool, 52>&& available_cards,
        bool single_chance_action = false
    );

    RoundNode(const RoundNode& other);

    Type getType() const override;
    ActionType getActionType() const;

    const vector<double>& getTerminalUtilities() const override;
    const vector<double>& getChanceProbabilities() const override;
    const vector<int>& getLegalActions() const override;

    shared_ptr<const RoundNode> applyActionTyped(int action) const override;

    shared_ptr<const RoundNode> applyActionLimitChances(int action) const;

    /**
     * Applies a sequence of chip increments via RoundView::collectBet (same as betting actions).
     * Throws if the street completes before all entries in `bets` are applied.
     */
    shared_ptr<const RoundNode> applyStageBets(
        const vector<int>& bets,
        bool limit_chances
    ) const;

    int getCurrentPlayer() const override;
    int getNumPlayers() const;
    string getInfoSetKeyString() const override;
    size_t getInfoSetKeyInt() const override;

    string toString() const override;
    string actionToString(int action) const override;
    BetType getActionBetType(int action) const;
    int getActionBetSize(int action) const;
    double getActionBetSizeInBB(int action) const;

    RoundInfoSet getCurrentPlayerInfoSet() const;
    optional<RoundInfoSetView> getCurrentPlayerInfoSetView() const;

    const RoundView& getRoundView() const;
private:
    static constexpr std::array<bool, 52> ALL_TRUE = []() {
        std::array<bool, 52> arr{};
        arr.fill(true);
        return arr;
    }();

    shared_ptr<ActionIdAsChipsMapper> bet_size_rules_;
    
    Round round_;
    array<bool, 52> available_cards_;
    ActionType action_type_;

    Type node_type_;
    vector<double> terminal_utilities_;
    vector<double> chance_probabilities_;
    vector<int> legal_actions_;

    void postBlinds();
    void computeChanceProbabilities();
    void computeLegalActions();
    void computeSingleLegalAction();
    void computeUtilities();

    static Type getType(const RoundView& round_view);
    static ActionType getActionType(const RoundView& round_view, Type node_type);

    static array<bool, 52> availableCardsFromRound(const RoundView& round_view);

    int getNextPlayerWithoutCards() const;

    void applyActionToRound(
        Round& update_round,
        array<bool, 52>& update_available_cards,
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
        int action_id
    ) const;

    void computeDealHandActions(bool single_action=false);
    void computeDealFlopActions(bool single_action=false);
    void computeDealTurnActions(bool single_action=false);
    void computeDealRiverActions(bool single_action=false);
    void computeBetActions();

    string getInitialConditionsInfoSet() const;
    string getHandInfoSet() const;
    string getBoardInfoset() const;
    string getBetsInfoset() const;
};
