#pragma once

#include "neo4j/neo4j_traversal.h"
#include "hand_data/bet_type.h"
#include <sstream>
#include <set>
#include <unordered_map>

namespace detail {
    /// Recursively unwraps wrapper types to get the underlying PokerRoundNode
    template<typename U>
    shared_ptr<const PokerRoundNode> unwrapToPokerNode(shared_ptr<const U> node) {
        if constexpr (requires { node->getWrappedNode(); }) {
            return unwrapToPokerNode(node->getWrappedNode());
        } else {
            return node;
        }
    }
}

template<typename T>
Neo4jTraversalWriter<T>::Neo4jTraversalWriter(const GraphTraversal<T>& traversal)
    : traversal_(traversal) {
}

template<typename T>
shared_ptr<const PokerRoundNode> Neo4jTraversalWriter<T>::getPokerNode(shared_ptr<const T> node) {
    return detail::unwrapToPokerNode(node);
}

template<typename T>
void Neo4jTraversalWriter<T>::setUrl(const string& url) {
    url_ = url;
    connector_.set_url(url);
}

template<typename T>
void Neo4jTraversalWriter<T>::setAuth(const string& user, const string& password) {
    connector_.set_basic_auth(user, password);
}

template<typename T>
void Neo4jTraversalWriter<T>::setBatchSize(size_t batch_size) {
    batch_size_ = batch_size;
}

template<typename T>
void Neo4jTraversalWriter<T>::setRelationshipType(const string& type) {
    relationship_type_ = type;
}

template<typename T>
size_t Neo4jTraversalWriter<T>::write() {
    current_round_id_ = getNextRoundId();
    createIndexes();
    writeRoundStartNode();
    writeNodes();
    writeEdges();
    return current_round_id_;
}

template<typename T>
size_t Neo4jTraversalWriter<T>::getNextRoundId() {
    string cypher = "MATCH (r:RoundStart) RETURN COALESCE(MAX(r.round_id), 0) + 1 AS next_id";
    auto response = executeCypher(cypher);
    checkResponse(response, "getNextRoundId");
    
    try {
        json response_json = json::parse(response.body);
        if (response_json.contains("results") && 
            !response_json["results"].empty() &&
            !response_json["results"][0]["data"].empty()) {
            return response_json["results"][0]["data"][0]["row"][0].get<size_t>();
        }
    } catch (const json::exception& e) {
        // Fall through to default
    }
    return 1;
}

template<typename T>
void Neo4jTraversalWriter<T>::deleteRound(size_t round_id) {
    string cypher = "MATCH (n {round_id: $round_id}) DETACH DELETE n";
    json parameters = {{"round_id", round_id}};
    auto response = executeCypher(cypher, parameters);
    checkResponse(response, "deleteRound");
}

template<typename T>
void Neo4jTraversalWriter<T>::clearAllRounds() {
    string cypher = "MATCH (n) WHERE n.round_id IS NOT NULL DETACH DELETE n";
    auto response = executeCypher(cypher);
    checkResponse(response, "clearAllRounds");
}

template<typename T>
void Neo4jTraversalWriter<T>::createIndexes() {
    vector<string> labels = {
        "RoundStart", "Terminal", "Player0", "Player1",
        "DealHand", "DealFlop", "DealTurn", "DealRiver"
    };
    
    for (const auto& label : labels) {
        string cypher = "CREATE INDEX IF NOT EXISTS FOR (n:" + label + ") ON (n.round_id)";
        executeCypher(cypher);
    }
    
    // Composite index for node lookups within a round
    for (const auto& label : labels) {
        string cypher = "CREATE INDEX IF NOT EXISTS FOR (n:" + label + ") ON (n.round_id, n.node_id)";
        executeCypher(cypher);
    }
}

template<typename T>
void Neo4jTraversalWriter<T>::writeRoundStartNode() {
    json props;
    props["round_id"] = current_round_id_;
    props["node_count"] = traversal_.getNodeCount();
    
    string cypher = "CREATE (n:RoundStart $props)";
    json parameters = {{"props", props}};
    auto response = executeCypher(cypher, parameters);
    checkResponse(response, "writeRoundStartNode");
}

template<typename T>
string Neo4jTraversalWriter<T>::getNodeLabel(shared_ptr<const PokerRoundNode> node) const {
    GameNode::Type type = node->getType();
    
    switch (type) {
        case GameNode::Type::Terminal:
            return "Terminal";
        case GameNode::Type::Chance: {
            // Use ActionType enum for chance node subtype
            PokerRoundNode::ActionType action_type = node->getActionType();
            switch (action_type) {
                case PokerRoundNode::ActionType::DEAL_HAND:
                    return "DealHand";
                case PokerRoundNode::ActionType::DEAL_FLOP:
                    return "DealFlop";
                case PokerRoundNode::ActionType::DEAL_TURN:
                    return "DealTurn";
                case PokerRoundNode::ActionType::DEAL_RIVER:
                    return "DealRiver";
                default:
                    throw runtime_error("Invalid action type for chance node");
            }
        }
        case GameNode::Type::Decision:
            return "Player" + to_string(node->getCurrentPlayer());
        default:
            return "Unknown";
    }
}


template<typename T>
void Neo4jTraversalWriter<T>::writeNodes() {
    size_t node_count = traversal_.getNodeCount();
    
    // Group nodes by their label
    unordered_map<string, vector<size_t>> nodes_by_label;
    for (size_t i = 0; i < node_count; ++i) {
        shared_ptr<const T> node = traversal_.getNode(i);
        shared_ptr<const PokerRoundNode> poker_node = getPokerNode(node);
        string label = getNodeLabel(poker_node);
        nodes_by_label[label].push_back(i);
    }
    
    // Write each label group separately
    for (const auto& [label, node_ids] : nodes_by_label) {
        for (size_t batch_start = 0; batch_start < node_ids.size(); batch_start += batch_size_) {
            size_t batch_end = min(batch_start + batch_size_, node_ids.size());
            
            json nodes_data = json::array();
            for (size_t i = batch_start; i < batch_end; ++i) {
                nodes_data.push_back(createNodeProperties(node_ids[i]));
            }
            
            string cypher = "UNWIND $nodes AS node "
                           "CREATE (n:" + label + ") "
                           "SET n = node";
            
            json parameters = {{"nodes", nodes_data}};
            auto response = executeCypher(cypher, parameters);
            checkResponse(response, "writeNodes " + label + " batch " + 
                         to_string(batch_start) + "-" + to_string(batch_end));
        }
    }
}

template<typename T>
void Neo4jTraversalWriter<T>::writeEdges() {
    size_t node_count = traversal_.getNodeCount();
    
    // Connect RoundStart to root node
    {
        shared_ptr<const T> root = traversal_.getNode(0);
        shared_ptr<const PokerRoundNode> poker_root = getPokerNode(root);
        string root_label = getNodeLabel(poker_root);
        string cypher = "MATCH (r:RoundStart {round_id: $round_id}) "
                       "MATCH (root:" + root_label + " {round_id: $round_id, node_id: 0}) "
                       "CREATE (r)-[:ROOT]->(root)";
        json parameters = {{"round_id", current_round_id_}};
        auto response = executeCypher(cypher, parameters);
        checkResponse(response, "writeEdges RoundStart->root");
    }
    
    // Helper to get relationship type based on action type
    auto getRelType = [](shared_ptr<const PokerRoundNode> node) -> string {
        PokerRoundNode::ActionType action_type = node->getActionType();
        switch (action_type) {
            case PokerRoundNode::ActionType::DEAL_HAND:
                return "Hand";
            case PokerRoundNode::ActionType::DEAL_FLOP:
                return "Flop";
            case PokerRoundNode::ActionType::DEAL_TURN:
                return "Turn";
            case PokerRoundNode::ActionType::DEAL_RIVER:
                return "River";
            case PokerRoundNode::ActionType::MAKE_BET:
                return "Bet";
            default:
                throw runtime_error("Invalid action type for edge");
        }
    };
    
    // Group edges by source label, target label, and relationship type
    // Key format: "SourceLabel->TargetLabel|RelType"
    unordered_map<string, vector<json>> edges_by_key;
    
    for (size_t parent_id = 0; parent_id < node_count; ++parent_id) {
        const auto& children = traversal_.getChildren(parent_id);
        if (children.empty()) continue;
        
        shared_ptr<const T> parent_node = traversal_.getNode(parent_id);
        shared_ptr<const PokerRoundNode> poker_parent = getPokerNode(parent_node);
        string source_label = getNodeLabel(poker_parent);
        string rel_type = getRelType(poker_parent);
        bool is_decision = (poker_parent->getType() == GameNode::Type::Decision);
        
        for (const auto& [action, child_id] : children) {
            shared_ptr<const T> child_node = traversal_.getNode(child_id);
            shared_ptr<const PokerRoundNode> poker_child = getPokerNode(child_node);
            string target_label = getNodeLabel(poker_child);
            string edge_key = source_label + "->" + target_label + "|" + rel_type;
            
            json edge;
            edge["source_id"] = parent_id;
            edge["target_id"] = child_id;
            edge["action"] = action;
            edge["action_string"] = poker_parent->actionToString(action);
            edge["stage"] = to_string(poker_parent->getRoundView().getCurrentStage());
            
            // Add bet info for decision nodes
            if (is_decision) {
                edge["player"] = poker_parent->getCurrentPlayer();
                BetType bet_type = poker_parent->getActionBetType(action);
                edge["bet_type"] = betTypeToString(bet_type);
                edge["bet_size"] = poker_parent->getActionBetSize(action);
                edge["bet_size_bb"] = poker_parent->getActionBetSizeInBB(action);
            }
            
            edges_by_key[edge_key].push_back(edge);
        }
    }
    
    // Write edges in batches
    for (const auto& [edge_key, edges] : edges_by_key) {
        // Parse key: "SourceLabel->TargetLabel|RelType"
        size_t arrow_pos = edge_key.find("->");
        size_t pipe_pos = edge_key.find("|");
        string source_label = edge_key.substr(0, arrow_pos);
        string target_label = edge_key.substr(arrow_pos + 2, pipe_pos - arrow_pos - 2);
        string rel_type = edge_key.substr(pipe_pos + 1);
        
        for (size_t batch_start = 0; batch_start < edges.size(); batch_start += batch_size_) {
            size_t batch_end = min(batch_start + batch_size_, edges.size());
            
            json edges_data = json::array();
            for (size_t i = batch_start; i < batch_end; ++i) {
                edges_data.push_back(edges[i]);
            }
            
            string cypher = "UNWIND $edges AS edge "
                           "MATCH (source:" + source_label + " {round_id: $round_id, node_id: edge.source_id}) "
                           "MATCH (target:" + target_label + " {round_id: $round_id, node_id: edge.target_id}) "
                           "CREATE (source)-[r:" + rel_type + "]->(target) "
                           "SET r = edge {.action, .action_string, .stage, .player, .bet_type, .bet_size, .bet_size_bb}";
            
            json parameters = {{"edges", edges_data}, {"round_id", current_round_id_}};
            auto response = executeCypher(cypher, parameters);
            checkResponse(response, "writeEdges " + rel_type + " " + source_label + "->" + target_label + 
                         " batch " + to_string(batch_start) + "-" + to_string(batch_end));
        }
    }
}

template<typename T>
json Neo4jTraversalWriter<T>::createNodeProperties(size_t node_id) const {
    shared_ptr<const T> node = traversal_.getNode(node_id);
    shared_ptr<const PokerRoundNode> poker_node = getPokerNode(node);
    const RoundView& view = poker_node->getRoundView();
    
    json props;
    props["round_id"] = current_round_id_;
    props["node_id"] = node_id;
    props["type"] = poker_node->getTypeString();
    props["representation"] = poker_node->toString();
    
    // Stage and game state info
    props["stage"] = to_string(view.getCurrentStage());
    
    // Convert chip values to BB
    double bb = view.getBigBlindValue();
    
    // Stacks in BB
    vector<double> stacks_bb;
    for (int stack : view.getPlayerStacks()) {
        stacks_bb.push_back(stack / bb);
    }
    props["stacks_bb"] = stacks_bb;
    
    // Current stage bets in BB
    vector<double> current_stage_bets_bb;
    for (int bet : view.getCurrentStageBets()) {
        current_stage_bets_bb.push_back(bet / bb);
    }
    props["current_stage_bets_bb"] = current_stage_bets_bb;
    
    // Total round bets in BB
    vector<double> total_round_bets_bb;
    for (int bet : view.getPlayerBets()) {
        total_round_bets_bb.push_back(bet / bb);
    }
    props["total_round_bets_bb"] = total_round_bets_bb;
    
    props["pot_bb"] = view.getTotalPot() / bb;
    props["folded"] = view.havePlayersFolded();
    
    GameNode::Type type = poker_node->getType();
    
    if (type != GameNode::Type::Terminal) {
        const auto& legal_actions = poker_node->getLegalActions();
        props["n_children"] = legal_actions.size();
        props["actions"] = legal_actions;
    }
    
    if (type == GameNode::Type::Terminal) {
        props["utilities"] = poker_node->getTerminalUtilities();
        
    } else if (type == GameNode::Type::Decision) {
        props["current_player"] = poker_node->getCurrentPlayer();
        props["info_set"] = poker_node->getInfoSetKeyString();
        
    } else if (type == GameNode::Type::Chance) {
        props["probabilities"] = poker_node->getChanceProbabilities();
    }
    
    // Parent info
    if (node_id > 0) {
        auto [parent_id, action] = traversal_.getParentAndAction(node_id);
        props["parent_id"] = parent_id;
        props["parent_action"] = action;
    }
    
    return props;
}

template<typename T>
CurlConnector::Response Neo4jTraversalWriter<T>::executeCypher(
    const string& cypher, 
    const json& parameters
) {
    json request_body = {
        {"statements", json::array({
            {
                {"statement", cypher},
                {"parameters", parameters}
            }
        })}
    };
    
    return connector_.post_json(request_body);
}

template<typename T>
void Neo4jTraversalWriter<T>::checkResponse(
    const CurlConnector::Response& response, 
    const string& operation
) {
    if (response.status < 200 || response.status >= 300) {
        throw runtime_error(
            "Neo4j " + operation + " failed with status " + to_string(response.status) + 
            ": " + response.body
        );
    }
    
    try {
        json response_json = json::parse(response.body);
        if (response_json.contains("errors") && !response_json["errors"].empty()) {
            ostringstream oss;
            oss << "Neo4j " << operation << " returned errors: ";
            for (const auto& error : response_json["errors"]) {
                if (error.contains("message")) {
                    oss << error["message"].get<string>() << "; ";
                }
            }
            throw runtime_error(oss.str());
        }
    } catch (const json::exception& e) {
        // If we can't parse, HTTP status check above is sufficient
    }
}

