#include <vector>
#include <memory>
#include <array>
#include "abstract/regret_data/regret_data_map.h"
#include "round_view/round.h"
#include "solver/crf_data.h"
#include "solver/infoset_data/infoset_key.h"

using namespace std;


class HollowRoundNode {
public:
    HollowRoundNode();

    virtual ~HollowRoundNode() = default;

    virtual void cardsUpdated() = 0;
};


class HollowActionNode : public HollowRoundNode {
public:
    HollowActionNode();

private:
    AllPlayersRoundActions action_history_;
    ActionKey action_key_;

    shared_ptr<CardsKeyStore<ClusterCardsKey>> cards_key_store_;

    shared_ptr<CFRData> cfr_data_;

    vector<shared_ptr<HollowRoundNode>> children_;
    
    int current_player_idx_;
    Stage current_stage_;
};


class HollowTerminalNode : public HollowRoundNode {
public:
    HollowTerminalNode();
private:
    Stage stage_;

    shared_ptr<RoundCards> round_cards_;

    vector<int> total_bets_;
    vector<Pot> contested_pots_;
};