#pragma once

#include "abstract/nodes/GameNode.h"
#include "game_model/kuhn_hand_data/kuhn_round_data.h"
#include <memory>
#include <vector>
#include <string>

using namespace std;

class KuhnGameNode : public GameNode {
public:
    KuhnGameNode(
        const KuhnRoundData& round_data = KuhnRoundData()
    );
    
    Type getType() const override;
    
    // Terminal Node function
    const vector<double>& getTerminalUtilities() const override;
    
    // Chance Node function  
    const vector<double>& getChanceProbabilities() const override;
    
    // Chance and Decision node functions
    const vector<int>& getLegalActions() const override;
    shared_ptr<const GameNode> applyAction(int action) const override;
    
    // Decision Node functions
    int getCurrentPlayer() const override;
    string getInfoSetKeyString() const override;
    size_t getInfoSetKeyInt() const override;


private:
    KuhnRoundData round_data_;

    Type type_;
    vector<double> terminal_utilities_;
    vector<double> chance_probabilities_;
    vector<int> legal_actions_;
    
    void computeTerminalUtilities();
    void computeChanceProbabilities();
    void computeChanceLegalActions();
    void computeDecisionLegalActions();

    void applyChanceAction(
        KuhnRoundData& new_round_data, int action
    ) const;
    
    void applyDecisionAction(
        KuhnRoundData& new_round_data, int action
    ) const;
};
