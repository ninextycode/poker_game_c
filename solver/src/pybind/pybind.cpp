#include "abstract/nodes/game_node.h"
#include "abstract/regret_data/regret_data.h"
#include "hand_data/bet_type.h"
#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "round_view/round_infoset.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/game_node/round_node.h"
#include "solver/binary_utils/serialization_utils.h"
#include "solver/infoset_data/cards_cluster_map.h"
#include "solver/infoset_data/cluster_cards_key.h"
#include "solver/infoset_data/cluster_cards_key_factory.h"
#include "solver/infoset_data/hash_action_key.h"
#include "solver/infoset_data/infoset_key.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/hand_range.h"
#include "solver/round_cards/round_cards.h"
#include "round_view/action_history.h"

#include <array>
#include <cstddef>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

namespace py = pybind11;

using namespace std;

using ClusterInfosetKey = InfoSetKey<ClusterCardsKey, HashActionKey>;

namespace {

string roundActionsToString(const RoundActions& streets) {
    ostringstream oss;
    oss << "[";
    for (size_t s = 0; s < streets.size(); ++s) {
        if (s > 0) {
            oss << ", ";
        }
        oss << "[";
        const vector<int>& acts = streets[s];
        for (size_t j = 0; j < acts.size(); ++j) {
            if (j > 0) {
                oss << ',';
            }
            oss << acts[j];
        }
        oss << "]";
    }
    oss << "]";
    return oss.str();
}

string clusterCardsKeyToString(const ClusterCardsKey& k) {
    ostringstream oss;
    oss << "ClusterCardsKey(hash=" << k.getHash() << ", clusters=[";
    const vector<uint32_t>& clusters = k.getClustersOnObservedStages();
    for (size_t i = 0; i < clusters.size(); ++i) {
        if (i > 0) {
            oss << ',';
        }
        oss << clusters[i];
    }
    oss << "])";
    return oss.str();
}

string hashActionKeyToString(const HashActionKey& k) {
    ostringstream oss;
    oss << "HashActionKey(hash=" << k.getHash() << ", action_history=" << roundActionsToString(k.getActionHistory())
        << ")";
    return oss.str();
}

string clusterInfosetKeyToString(const ClusterInfosetKey& k) {
    ostringstream oss;
    oss << "ClusterInfosetKey(hash=" << k.getHash() << ", cards=" << clusterCardsKeyToString(k.cardsKey())
        << ", action_key=" << hashActionKeyToString(k.actionKey()) << ")";
    return oss.str();
}

py::bytes py_bytes_from_byte_vec(const vector<byte>& v) {
    return py::bytes(reinterpret_cast<const char*>(v.data()), v.size());
}

vector<byte> byte_vec_from_py_bytes(py::bytes b) {
    string s = static_cast<string>(b);
    vector<byte> out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        out.push_back(static_cast<byte>(c));
    }
    return out;
}

} // namespace

PYBIND11_MODULE(solver_py, m) {
    m.doc() = "Solver: infoset keys, cluster maps, CFR regret data";

    py::module_ gm = py::module_::import("game_model_py");
    m.attr("BetType") = gm.attr("BetType");

    m.attr("CARD_NOT_SET") = Card::NOT_SET;

    py::enum_<Stage>(m, "Stage")
        .value("PREFLOP", PREFLOP)
        .value("FLOP", FLOP)
        .value("TURN", TURN)
        .value("RIVER", RIVER)
        .value("SHOWDOWN", SHOWDOWN)
        .export_values();

    py::enum_<GameNode::Type>(m, "GameNodeType")
        .value("Terminal", GameNode::Type::Terminal)
        .value("Chance", GameNode::Type::Chance)
        .value("Decision", GameNode::Type::Decision)
        .export_values();

    py::enum_<RoundNode::ActionType>(m, "RoundNodeActionType")
        .value("DEAL_HAND", RoundNode::ActionType::DEAL_HAND)
        .value("DEAL_FLOP", RoundNode::ActionType::DEAL_FLOP)
        .value("DEAL_TURN", RoundNode::ActionType::DEAL_TURN)
        .value("DEAL_RIVER", RoundNode::ActionType::DEAL_RIVER)
        .value("MAKE_BET", RoundNode::ActionType::MAKE_BET)
        .value("END", RoundNode::ActionType::END)
        .export_values();

    py::class_<ActionIdAsChipsMapper::BetSizeRules>(m, "BetSizeRules")
        .def(py::init<>())
        .def_readwrite("preflop_bet_sizes_bb", &ActionIdAsChipsMapper::BetSizeRules::preflop_bet_sizes_bb)
        .def_readwrite("flop_bet_sizes_p_pot", &ActionIdAsChipsMapper::BetSizeRules::flop_bet_sizes_p_pot)
        .def_readwrite("turn_bet_sizes_p_pot", &ActionIdAsChipsMapper::BetSizeRules::turn_bet_sizes_p_pot)
        .def_readwrite("river_bet_sizes_p_pot", &ActionIdAsChipsMapper::BetSizeRules::river_bet_sizes_p_pot)
        .def_readwrite("preflop_raise_size_p_bet", &ActionIdAsChipsMapper::BetSizeRules::preflop_raise_size_p_bet)
        .def_readwrite("flop_raise_size_p_bet", &ActionIdAsChipsMapper::BetSizeRules::flop_raise_size_p_bet)
        .def_readwrite("turn_raise_size_p_bet", &ActionIdAsChipsMapper::BetSizeRules::turn_raise_size_p_bet)
        .def_readwrite("river_raise_size_p_bet", &ActionIdAsChipsMapper::BetSizeRules::river_raise_size_p_bet)
        .def_readwrite("min_spr_for_allin", &ActionIdAsChipsMapper::BetSizeRules::min_spr_for_allin)
        .def_readwrite("add_geometric_bet", &ActionIdAsChipsMapper::BetSizeRules::add_geometric_bet)
        .def_readwrite("add_geometric_raise", &ActionIdAsChipsMapper::BetSizeRules::add_geometric_raise)
        .def_readwrite("add_min_raise", &ActionIdAsChipsMapper::BetSizeRules::add_min_raise)
        .def_readwrite("max_preflop_n_bet", &ActionIdAsChipsMapper::BetSizeRules::max_preflop_n_bet)
        .def_readwrite("max_flop_n_raise", &ActionIdAsChipsMapper::BetSizeRules::max_flop_n_raise)
        .def_readwrite("max_turn_n_raise", &ActionIdAsChipsMapper::BetSizeRules::max_turn_n_raise)
        .def_readwrite("max_river_n_raise", &ActionIdAsChipsMapper::BetSizeRules::max_river_n_raise)
        .def_readwrite("epsilon_merge_threshold", &ActionIdAsChipsMapper::BetSizeRules::epsilon_merge_threshold)
        .def(
            "get_stage_max_n_raises",
            &ActionIdAsChipsMapper::BetSizeRules::getStageMaxNRaises,
            py::arg("stage")
        )
        .def(
            "serialize",
            [](const ActionIdAsChipsMapper::BetSizeRules& r) {
                return py_bytes_from_byte_vec(r.serialize());
            }
        )
        .def_static(
            "deserialize",
            [](py::bytes b) {
                return ActionIdAsChipsMapper::BetSizeRules::deserialize(byte_vec_from_py_bytes(b));
            },
            py::arg("data")
        );

    py::class_<ActionIdAsChipsMapper, shared_ptr<ActionIdAsChipsMapper>>(m, "ActionIdAsChipsMapper")
        .def(py::init<const ActionIdAsChipsMapper::BetSizeRules&>(), py::arg("bet_size_rules"))
        .def(
            "get_legal_actions",
            [](const ActionIdAsChipsMapper& mapper, const shared_ptr<const RoundNode>& node) {
                return mapper.getLegalActions(node->getRoundView());
            },
            py::arg("round_node")
        )
        .def(
            "get_bet_size",
            [](const ActionIdAsChipsMapper& mapper, const shared_ptr<const RoundNode>& node, int action_id) {
                return mapper.getBetSize(action_id, node->getRoundView());
            },
            py::arg("round_node"),
            py::arg("action_id")
        )
        .def_static(
            "get_n_bets",
            [](const shared_ptr<const RoundNode>& node) {
                return ActionIdAsChipsMapper::getNBets(node->getRoundView());
            },
            py::arg("round_node")
        );

    py::class_<GameHeader>(m, "GameHeader")
        .def_readonly("n_players", &GameHeader::n_players)
        .def_readonly("starting_stack_bb", &GameHeader::starting_stack_bb)
        .def_readonly("bet_size_rules", &GameHeader::bet_size_rules);

    py::class_<RoundInfoSet>(m, "RoundInfoSet")
        .def(
            "get_canonical_form_cards",
            [](const RoundInfoSet& r) { return r.getCanonicalFormCards(); }
        )
        .def(
            "get_action_history",
            [](const RoundInfoSet& r) {
                const RoundActions& act = r.getActionHistory();
                vector<vector<int>> out;
                out.reserve(4);
                for (const auto& street : act) {
                    out.push_back(street);
                }
                return out;
            }
        )
        .def("to_json_string", &RoundInfoSet::toJsonString)
        .def(
            "to_bytes",
            [](const RoundInfoSet& r) { return py_bytes_from_byte_vec(r.toBytes()); }
        )
        .def_static(
            "from_bytes",
            [](py::bytes b) { return RoundInfoSet::fromBytes(byte_vec_from_py_bytes(b)); },
            py::arg("data")
        );

    py::class_<RoundNode, shared_ptr<RoundNode>>(m, "RoundNode")
        .def(
            py::init([](double starting_stack_bb, int n_players, shared_ptr<ActionIdAsChipsMapper> mapper) {
                return make_shared<RoundNode>(starting_stack_bb, n_players, std::move(mapper));
            }),
            py::arg("starting_stack_bb"),
            py::arg("n_players"),
            py::arg("mapper")
        )
        .def("get_type", [](const RoundNode& n) { return n.getType(); })
        .def(
            "get_action_type",
            [](const RoundNode& n) { return n.getActionType(); }
        )
        .def("get_num_players", &RoundNode::getNumPlayers)
        .def("get_current_player", &RoundNode::getCurrentPlayer)
        .def(
            "get_current_stage",
            [](const RoundNode& n) { return n.getRoundView().getCurrentStage(); },
            "Betting stage from the underlying RoundView (use with ClusterCardsKeyFactory.create_cards_key)."
        )
        .def("get_legal_actions", &RoundNode::getLegalActions, py::return_value_policy::reference_internal)
        .def(
            "apply_action_typed",
            &RoundNode::applyActionTyped,
            py::arg("action")
        )
        .def(
            "apply_action_limit_chances",
            &RoundNode::applyActionLimitChances,
            py::arg("action"),
            "Like apply_action_typed, but child chance nodes are built with a single legal "
            "outcome (matches hollow tree / CFR traversal optimization)."
        )
        .def(
            "skip_deal_hand",
            &RoundNode::skipDealHand,
            py::arg("limit_chances") = false,
            "Advance hole-deal assignment without a deck-backed deal action (see RoundNode::skipDealHand)."
        )
        .def(
            "apply_stage_bets",
            &RoundNode::applyStageBets,
            py::arg("bets"),
            py::arg("limit_chances") = false,
            "Apply one chip increment per seat in order for the current betting round "
            "(same as hollow_mccfr_track_postflop preflop line)."
        )
        .def(
            "get_big_blind_value",
            [](const RoundNode& n) { return n.getRoundView().getBigBlindValue(); },
            "Big blind in chips (e.g. 1000 when SB=500)."
        )
        .def(
            "get_terminal_utilities",
            &RoundNode::getTerminalUtilities,
            py::return_value_policy::reference_internal
        )
        .def(
            "get_chance_probabilities",
            &RoundNode::getChanceProbabilities,
            py::return_value_policy::reference_internal
        )
        .def("action_to_string", &RoundNode::actionToString, py::arg("action"))
        .def("get_action_bet_type", &RoundNode::getActionBetType, py::arg("action"))
        .def("get_action_bet_size", &RoundNode::getActionBetSize, py::arg("action"))
        .def("get_action_bet_size_in_bb", &RoundNode::getActionBetSizeInBB, py::arg("action"))
        .def("to_string", &RoundNode::toString)
        .def("get_current_player_infoset", &RoundNode::getCurrentPlayerInfoSet)
        .def(
            "get_community_cards",
            [](const RoundNode& n) {
                const vector<uint8_t>& b = n.getRoundView().getCommunityCards();
                return vector<uint8_t>(b.begin(), b.end());
            },
            "Board cards from RoundView (variable length; NOT_SET for undealt slots). "
            "RoundInfoSet stores only canonical cards + action history."
        );

    py::class_<ClusterCardsKey>(m, "ClusterCardsKey")
        .def(py::init<vector<uint32_t>>(), py::arg("clusters_on_observed_stages"))
        .def(
            "get_hash",
            [](const ClusterCardsKey& k) { return static_cast<size_t>(k.getHash()); }
        )
        .def(
            "__hash__",
            [](const ClusterCardsKey& k) { return static_cast<size_t>(k.getHash()); }
        )
        .def(
            "__eq__",
            [](const ClusterCardsKey& a, const ClusterCardsKey& b) { return a == b; }
        )
        .def("__str__", [](const ClusterCardsKey& k) { return clusterCardsKeyToString(k); })
        .def("__repr__", [](const ClusterCardsKey& k) { return clusterCardsKeyToString(k); })
        .def(
            "get_clusters_on_observed_stages",
            [](const ClusterCardsKey& k) {
                const vector<uint32_t>& v = k.getClustersOnObservedStages();
                return vector<uint32_t>(v.begin(), v.end());
            },
            "Cluster id per observed street (preflop through current), same order as training."
        )
        .def(
            "serialize",
            [](const ClusterCardsKey& k) { return py_bytes_from_byte_vec(k.serialize()); }
        )
        .def_static(
            "deserialize",
            [](py::bytes b) { return ClusterCardsKey::deserialize(byte_vec_from_py_bytes(b)); }
        )
        .def_static(
            "from_state_dependent_canonical",
            [](const vector<uint8_t>& state_dependent_canonical, const CardsClusterMap& mapper) {
                return ClusterCardsKey::fromStateDependentCanonical(
                    state_dependent_canonical, mapper
                );
            },
            py::arg("state_dependent_canonical"),
            py::arg("mapper"),
            "Build clusters from stage-dependent canonical cards (length 2, 5, 6, or 7); "
            "see ClusterCardsKey::fromStateDependentCanonical."
        );

    py::class_<HashActionKey>(m, "HashActionKey")
        .def(py::init<const RoundActions&>(), py::arg("round_actions"))
        .def_static(
            "from_round_actions",
            [](const vector<vector<int>>& streets) {
                if (streets.size() != 4) {
                    throw invalid_argument("HashActionKey: expected 4 streets (preflop..river)");
                }
                RoundActions a{};
                for (int i = 0; i < 4; ++i) {
                    a[static_cast<size_t>(i)] = streets[static_cast<size_t>(i)];
                }
                return HashActionKey::fromRoundActions(a);
            }
        )
        .def(
            "get_hash",
            [](const HashActionKey& k) { return static_cast<size_t>(k.getHash()); }
        )
        .def(
            "__hash__",
            [](const HashActionKey& k) { return static_cast<size_t>(k.getHash()); }
        )
        .def(
            "__eq__",
            [](const HashActionKey& a, const HashActionKey& b) { return a == b; }
        )
        .def("__str__", [](const HashActionKey& k) { return hashActionKeyToString(k); })
        .def("__repr__", [](const HashActionKey& k) { return hashActionKeyToString(k); })
        .def(
            "get_action_history",
            [](const HashActionKey& h) {
                const RoundActions& r = h.getActionHistory();
                vector<vector<int>> out;
                out.reserve(4);
                for (const auto& street : r) {
                    out.push_back(street);
                }
                return out;
            }
        )
        .def(
            "serialize",
            [](const HashActionKey& k) { return py_bytes_from_byte_vec(k.serialize()); }
        )
        .def_static(
            "deserialize",
            [](py::bytes b) { return HashActionKey::deserialize(byte_vec_from_py_bytes(b)); }
        );

    py::class_<ClusterInfosetKey>(m, "ClusterInfosetKey")
        .def(py::init<const ClusterCardsKey&, const HashActionKey&>(), py::arg("cards_key"), py::arg("action_key"))
        .def("cards_key", [](const ClusterInfosetKey& k) -> const ClusterCardsKey& { return k.cardsKey(); })
        .def("action_key", [](const ClusterInfosetKey& k) -> const HashActionKey& { return k.actionKey(); })
        .def(
            "get_hash",
            [](const ClusterInfosetKey& k) { return static_cast<size_t>(k.getHash()); }
        )
        .def(
            "__hash__",
            [](const ClusterInfosetKey& k) { return static_cast<size_t>(k.getHash()); }
        )
        .def(
            "__eq__",
            [](const ClusterInfosetKey& a, const ClusterInfosetKey& b) { return a == b; }
        )
        .def("__str__", [](const ClusterInfosetKey& k) { return clusterInfosetKeyToString(k); })
        .def("__repr__", [](const ClusterInfosetKey& k) { return clusterInfosetKeyToString(k); })
        .def(
            "serialize",
            [](const ClusterInfosetKey& k) { return py_bytes_from_byte_vec(k.serialize()); }
        )
        .def_static(
            "deserialize",
            [](py::bytes b) { return ClusterInfosetKey::deserialize(byte_vec_from_py_bytes(b)); }
        );

    py::class_<CardsClusterMap, shared_ptr<CardsClusterMap>>(m, "CardsClusterMap")
        .def(
            py::init([](const string& cluster_data_folder) {
                return make_shared<CardsClusterMap>(
                    CardsClusterMap::readCardsClusterMap(cluster_data_folder)
                );
            }),
            py::arg("cluster_data_folder"),
            "Load flop/turn/river cluster tables from cluster_data_folder "
            "(flop_clusters.bin, turn_clusters.bin, river_clusters.bin)."
        )
        .def(
            "get_n_clusters",
            [](const CardsClusterMap& ccm, Stage stage) { return ccm.getNClusters(stage); },
            py::arg("stage")
        )
        .def(
            "get_cluster",
            [](const CardsClusterMap& ccm, const vector<uint8_t>& canonical_cards) {
                return ccm.getCluster(canonical_cards);
            },
            py::arg("canonical_cards")
        )
        .def(
            "get_cluster_for_stage",
            [](const CardsClusterMap& ccm, const vector<uint8_t>& canonical_cards, Stage stage) {
                return ccm.getCluster(canonical_cards, stage);
            },
            py::arg("canonical_cards"),
            py::arg("stage")
        )
        .def(
            "get_preflop_cluster_hand",
            [](const CardsClusterMap& ccm, const vector<uint8_t>& hand) {
                if (hand.size() != 2) {
                    throw invalid_argument("hand must have length 2");
                }
                return ccm.getPreflopCluster(Hand{hand[0], hand[1]});
            },
            py::arg("hand")
        )
        .def(
            "get_preflop_cluster",
            [](const CardsClusterMap& ccm, const vector<uint8_t>& cards) {
                return ccm.getPreflopCluster(cards);
            },
            py::arg("canonical_cards")
        )
        .def(
            "get_flop_cluster",
            [](const CardsClusterMap& ccm, const vector<uint8_t>& cards) {
                return ccm.getFlopCluster(cards);
            },
            py::arg("canonical_cards")
        )
        .def(
            "get_turn_cluster",
            [](const CardsClusterMap& ccm, const vector<uint8_t>& cards) {
                return ccm.getTurnCluster(cards);
            },
            py::arg("canonical_cards")
        )
        .def(
            "get_river_cluster",
            [](const CardsClusterMap& ccm, const vector<uint8_t>& cards) {
                return ccm.getRiverCluster(cards);
            },
            py::arg("canonical_cards")
        );

    py::class_<ClusterCardsKeyFactory>(m, "ClusterCardsKeyFactory")
        .def(
            py::init<shared_ptr<const CardsClusterMap>>(),
            py::arg("cards_cluster_mapper")
        )
        .def(
            "create_cards_key",
            &ClusterCardsKeyFactory::createCardsKey,
            py::arg("round_cards"),
            py::arg("stage"),
            py::arg("player_idx")
        );

    py::class_<HandRange>(m, "HandRange", "1326 weighted preflop hands (canonical indices).")
        .def(py::init<>())
        .def(
            "set_weights_by_canonical_preflop",
            &HandRange::setWeightsByCanonicalPreflop,
            py::arg("weights")
        )
        .def(
            "set_weight",
            static_cast<void (HandRange::*)(uint8_t, uint8_t, double)>(&HandRange::setWeight),
            py::arg("card1"),
            py::arg("card2"),
            py::arg("weight")
        )
        .def(
            "set_weight_ranked",
            static_cast<void (HandRange::*)(uint8_t, uint8_t, bool, double)>(&HandRange::setWeight),
            py::arg("rank1"),
            py::arg("rank2"),
            py::arg("suited"),
            py::arg("weight")
        );

    py::class_<CardSampler>(m, "CardSampler", "Random dealing: weighted hole cards and board runout.")
        .def(
            py::init<int, uint64_t>(),
            py::arg("n_players"),
            py::arg("seed"),
            "Uniform random hole cards (no per-player range weights)."
        )
        .def(
            py::init<vector<optional<HandRange>>, uint64_t>(),
            py::arg("player_ranges"),
            py::arg("seed"),
            "Per-player optional HandRange (None = uniform over 1326). Same length as number of players."
        )
        .def("seed", &CardSampler::seed, py::arg("s"))
        .def(
            "sample_into_round_cards",
            [](CardSampler& cs, RoundCards& rc) {
                vector<Hand> hands;
                array<uint8_t, 5> community_cards{};
                cs.sampleRoundCards(hands, community_cards);
                rc.updateCards(hands, community_cards);
            },
            py::arg("round_cards"),
            "Deal hole cards and full board according to frozen state and weights; writes into round_cards."
        )
        .def("freeze_hand", &CardSampler::freezeHand, py::arg("player_idx"), py::arg("hand"))
        .def("freeze_flop", &CardSampler::freezeFlop, py::arg("flop"))
        .def("freeze_turn", &CardSampler::freezeTurn, py::arg("turn"))
        .def("freeze_river", &CardSampler::freezeRiver, py::arg("river"))
        .def("unfreeze_all", &CardSampler::unfreezeAll);

    py::class_<RoundCards>(m, "RoundCards", "Hole cards, board, and canonical card encodings per street.")
        .def(py::init<int>(), py::arg("n_players"))
        .def(
            py::init<int, vector<int>>(),
            py::arg("n_players"),
            py::arg("dead_players"),
            "Player indices in dead_players have no hole cards (e.g. folded preflop)."
        )
        .def("is_dead_player", &RoundCards::isPlayerDead, py::arg("player_idx"))
        .def("flop_is_set", &RoundCards::isFlopSet)
        .def("hands_are_set", &RoundCards::areHandsSet)
        .def("turn_card_is_set", &RoundCards::isTurnSet)
        .def("river_card_is_set", &RoundCards::isRiverSet)
        .def("reset", &RoundCards::reset)
        .def(
            "set_hands",
            [](RoundCards& rc, const vector<vector<uint8_t>>& hands_py) {
                if (static_cast<int>(hands_py.size()) != static_cast<int>(rc.getAlivePlayers().size())) {
                    throw invalid_argument("set_hands: hands length must match number of alive players");
                }
                vector<Hand> hands;
                hands.reserve(hands_py.size());
                for (const auto& h : hands_py) {
                    if (h.size() != 2) {
                        throw invalid_argument("set_hands: each hand must have length 2");
                    }
                    hands.push_back(Hand{h[0], h[1]});
                }
                rc.setHands(hands);
            },
            py::arg("player_hands")
        )
        .def(
            "set_hand",
            [](RoundCards& rc, int player_idx, const vector<uint8_t>& h) {
                if (h.size() != 2) {
                    throw invalid_argument("set_hand: hand must have length 2");
                }
                rc.setHand(player_idx, Hand{h[0], h[1]});
            },
            py::arg("player_idx"),
            py::arg("hole_cards")
        )
        .def(
            "set_flop",
            [](RoundCards& rc, const vector<uint8_t>& flop_py, bool keep_next_stages) {
                if (flop_py.size() != 3) {
                    throw invalid_argument("set_flop: flop must have length 3");
                }
                array<uint8_t, 3> flop = {flop_py[0], flop_py[1], flop_py[2]};
                rc.setFlop(flop, keep_next_stages);
            },
            py::arg("flop"),
            py::arg("keep_next_stages") = true
        )
        .def(
            "set_turn",
            static_cast<void (RoundCards::*)(uint8_t, bool)>(&RoundCards::setTurn),
            py::arg("turn_card"),
            py::arg("keep_next_stages") = true
        )
        .def("set_river", &RoundCards::setRiver, py::arg("river_card"))
        .def("get_number_of_players", &RoundCards::getNumberOfPlayers)
        .def("get_dead_players", &RoundCards::getDeadPlayers)
        .def("get_alive_players", &RoundCards::getAlivePlayers)
        .def("is_player_alive", &RoundCards::isPlayerAlive, py::arg("player_idx"))
        .def("get_player_alive_mask", &RoundCards::getPlayerAliveMask)
        .def(
            "update_cards",
            [](RoundCards& rc, const vector<vector<uint8_t>>& hands_py, const vector<uint8_t>& comm_py) {
                if (comm_py.size() != 5) {
                    throw invalid_argument("community_cards must have length 5");
                }
                if (static_cast<int>(hands_py.size()) != rc.getNumberOfPlayers()) {
                    throw invalid_argument("hands length must match n_players");
                }
                vector<Hand> hands;
                hands.reserve(hands_py.size());
                for (const auto& h : hands_py) {
                    if (h.size() != 2) {
                        throw invalid_argument("each hand must have 2 card indices");
                    }
                    hands.push_back(Hand{h[0], h[1]});
                }
                array<uint8_t, 5> comm{};
                for (size_t i = 0; i < 5; ++i) {
                    comm[i] = comm_py[i];
                }
                rc.updateCards(hands, comm);
            },
            py::arg("player_hands"),
            py::arg("community_cards")
        )
        .def(
            "get_cards",
            &RoundCards::getCards,
            py::arg("stage"),
            py::arg("player_idx")
        )
        .def(
            "get_player_hand",
            [](const RoundCards& rc, int player_idx) {
                const Hand& h = rc.getPlayerHand(player_idx);
                return vector<uint8_t>{h[0], h[1]};
            },
            py::arg("player_idx")
        )
        .def(
            "get_community_cards",
            [](const RoundCards& rc, Stage stage) { return rc.getCommunityCards(stage); },
            py::arg("stage")
        )
        .def(
            "get_community_board",
            [](const RoundCards& rc) {
                const array<uint8_t, 5>& b = rc.getCommunityCards();
                return vector<uint8_t>(b.begin(), b.end());
            }
        )
        .def(
            "get_player_hands",
            [](const RoundCards& rc) {
                vector<vector<uint8_t>> out;
                const vector<int>& alive = rc.getAlivePlayers();
                out.reserve(alive.size());
                for (int p : alive) {
                    const Hand& h = rc.getPlayerHand(p);
                    out.push_back(vector<uint8_t>{h[0], h[1]});
                }
                return out;
            }
        )
        .def(
            "get_canonical_hand_preflop",
            [](const RoundCards& rc, int player_idx) {
                const Hand& h = rc.getCanonicalHandPreflop(player_idx);
                return vector<uint8_t>{h[0], h[1]};
            },
            py::arg("player_idx")
        )
        .def(
            "get_stage_independent_canonical_flop",
            [](const RoundCards& rc, int player_idx) {
                const array<uint8_t, 5>& a = rc.getStageIndependentCanonicalFlop(player_idx);
                return vector<uint8_t>(a.begin(), a.end());
            },
            py::arg("player_idx")
        )
        .def(
            "get_stage_independent_canonical_turn",
            [](const RoundCards& rc, int player_idx) {
                const array<uint8_t, 6>& a = rc.getStageIndependentCanonicalTurn(player_idx);
                return vector<uint8_t>(a.begin(), a.end());
            },
            py::arg("player_idx")
        )
        .def(
            "get_stage_independent_canonical_river",
            [](const RoundCards& rc, int player_idx) {
                const array<uint8_t, 7>& a = rc.getStageIndependentCanonicalRiver(player_idx);
                return vector<uint8_t>(a.begin(), a.end());
            },
            py::arg("player_idx")
        )
        .def(
            "get_stage_dependent_canonical_flop",
            [](const RoundCards& rc, int player_idx) {
                const array<uint8_t, 5>& a = rc.getStageDependentCanonicalFlop(player_idx);
                return vector<uint8_t>(a.begin(), a.end());
            },
            py::arg("player_idx")
        )
        .def(
            "get_stage_dependent_canonical_turn",
            [](const RoundCards& rc, int player_idx) {
                const array<uint8_t, 6>& a = rc.getStageDependentCanonicalTurn(player_idx);
                return vector<uint8_t>(a.begin(), a.end());
            },
            py::arg("player_idx")
        )
        .def(
            "get_stage_dependent_canonical_river",
            [](const RoundCards& rc, int player_idx) {
                const array<uint8_t, 7>& a = rc.getStageDependentCanonicalRiver(player_idx);
                return vector<uint8_t>(a.begin(), a.end());
            },
            py::arg("player_idx")
        );

    py::class_<RegretData>(m, "RegretData")
        .def(py::init<int>(), py::arg("n_actions"))
        .def(py::init<const RegretData&>())
        .def(
            "get_instant_regret",
            &RegretData::getInstantRegret,
            py::return_value_policy::reference_internal
        )
        .def(
            "get_regret_sum",
            &RegretData::getRegretSum,
            py::return_value_policy::reference_internal
        )
        .def(
            "get_regret_sum_strategy",
            py::overload_cast<>(&RegretData::getRegretSumStrategy, py::const_)
        )
        .def(
            "get_cumulative_strategy",
            py::overload_cast<>(&RegretData::getCumulativeStrategy, py::const_)
        )
        .def("set_instant_regret", &RegretData::setInstantRegret)
        .def("accumulate_regret", &RegretData::accumulateRegret)
        .def("accumulate_strategy", &RegretData::accumulateStrategy);

    py::class_<SerializationUtils>(m, "SerializationUtils", "CFR regret and game-tree serialization utilities.")
        .def_static(
            "read_game_header",
            [](const string& path) { return SerializationUtils::readGameHeader(path); },
            py::arg("path"),
            "Read n_players, starting_stack_bb, and bet_size_rules from a hollow tree file without loading nodes."
        )
        .def_static(
            "serialize_regret_data",
            [](const RegretData& r) {
                return py_bytes_from_byte_vec(SerializationUtils::serializeRegretData(r));
            },
            py::arg("regret")
        )
        .def_static(
            "deserialize_regret_data",
            [](py::bytes b) { return SerializationUtils::deserializeRegretData(byte_vec_from_py_bytes(b)); },
            py::arg("data")
        )
        .def_static(
            "deserialize_infoset_regret_map",
            [](const string& path) {
                ifstream in(path, ios::binary);
                if (!in) {
                    throw runtime_error("deserialize_infoset_regret_map: failed to open " + path);
                }
                return SerializationUtils::deserializeInfoSetRegretMap<ClusterInfosetKey>(in);
            },
            py::arg("path"),
            "Load a regret checkpoint (.bin) written by serialize_infoset_regret_map; returns dict[ClusterInfosetKey, RegretData]."
        );
}
