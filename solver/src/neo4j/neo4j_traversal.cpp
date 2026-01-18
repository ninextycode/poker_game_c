#include "neo4j/neo4j_traversal.h"
#include "hand_data/bet_type.h"
#include <sstream>
#include <set>
#include <unordered_map>

Neo4jTraversalWriter::Neo4jTraversalWriter(const GraphTraversal<PokerRoundNode>& traversal)
    : traversal_(traversal) {
}

void Neo4jTraversalWriter::setUrl(const string& url) {
    url_ = url;
    connector_.set_url(url);
}

void Neo4jTraversalWriter::setAuth(const string& user, const string& password) {
    connector_.set_basic_auth(user, password);
}

void Neo4jTraversalWriter::setBatchSize(size_t batch_size) {
    batch_size_ = batch_size;
}

void Neo4jTraversalWriter::setRelationshipType(const string& type) {
    relationship_type_ = type;
}

size_t Neo4jTraversalWriter::write() {
    current_round_id_ = getNextRoundId();
    createIndexes();
    writeRoundStartNode();
    writeNodes();
    writeEdges();
    return current_round_id_;
}

size_t Neo4jTraversalWriter::getNextRoundId() {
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

void Neo4jTraversalWriter::deleteRound(size_t round_id) {
    string cypher = "MATCH (n {round_id: $round_id}) DETACH DELETE n";
    json parameters = {{"round_id", round_id}};
    auto response = executeCypher(cypher, parameters);
    checkResponse(response, "deleteRound");
}

void Neo4jTraversalWriter::clearAllRounds() {
    string cypher = "MATCH (n) WHERE n.round_id IS NOT NULL DETACH DELETE n";
    auto response = executeCypher(cypher);
    checkResponse(response, "clearAllRounds");
}

void Neo4jTraversalWriter::createIndexes() {
    vector<string> labels = {"RoundStart", "Chance", "Terminal", "Player0", "Player1"};
    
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

void Neo4jTraversalWriter::writeRoundStartNode() {
    json props;
    props["round_id"] = current_round_id_;
    props["node_count"] = traversal_.getNodeCount();
    
    string cypher = "CREATE (n:RoundStart $props)";
    json parameters = {{"props", props}};
    auto response = executeCypher(cypher, parameters);
    checkResponse(response, "writeRoundStartNode");
}

string Neo4jTraversalWriter::getNodeLabel(shared_ptr<const PokerRoundNode> node) const {
    GameNode::Type type = node->getType();
    
    switch (type) {
        case GameNode::Type::Terminal:
            return "Terminal";
        case GameNode::Type::Chance:
            return "Chance";
        case GameNode::Type::Decision:
            return "Player" + to_string(node->getCurrentPlayer());
        default:
            return "Unknown";
    }
}

string Neo4jTraversalWriter::stageToString(Stage stage) {
    switch (stage) {
        case PREFLOP: return "Preflop";
        case FLOP: return "Flop";
        case TURN: return "Turn";
        case RIVER: return "River";
        case SHOWDOWN: return "Showdown";
        default: return "Unknown";
    }
}

void Neo4jTraversalWriter::writeNodes() {
    size_t node_count = traversal_.getNodeCount();
    
    // Group nodes by their label
    unordered_map<string, vector<size_t>> nodes_by_label;
    for (size_t i = 0; i < node_count; ++i) {
        shared_ptr<const PokerRoundNode> node = traversal_.getNode(i);
        string label = getNodeLabel(node);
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

void Neo4jTraversalWriter::writeEdges() {
    size_t node_count = traversal_.getNodeCount();
    
    // Connect RoundStart to root node
    {
        shared_ptr<const PokerRoundNode> root = traversal_.getNode(0);
        string root_label = getNodeLabel(root);
        string cypher = "MATCH (r:RoundStart {round_id: $round_id}) "
                       "MATCH (root:" + root_label + " {round_id: $round_id, node_id: 0}) "
                       "CREATE (r)-[:ROOT]->(root)";
        json parameters = {{"round_id", current_round_id_}};
        auto response = executeCypher(cypher, parameters);
        checkResponse(response, "writeEdges RoundStart->root");
    }
    
    // Group edges by source and target labels
    unordered_map<string, vector<json>> edges_by_labels;
    
    for (size_t parent_id = 0; parent_id < node_count; ++parent_id) {
        const auto& children = traversal_.getChildren(parent_id);
        if (children.empty()) continue;
        
        shared_ptr<const PokerRoundNode> parent_node = traversal_.getNode(parent_id);
        string source_label = getNodeLabel(parent_node);
        bool is_decision = (parent_node->getType() == GameNode::Type::Decision);
        
        for (const auto& [action, child_id] : children) {
            shared_ptr<const PokerRoundNode> child_node = traversal_.getNode(child_id);
            string target_label = getNodeLabel(child_node);
            string label_key = source_label + "->" + target_label;
            
            json edge;
            edge["source_id"] = parent_id;
            edge["target_id"] = child_id;
            edge["action"] = action;
            edge["action_string"] = parent_node->actionToString(action);
            
            // Add bet info for decision nodes
            if (is_decision) {
                BetType bet_type = parent_node->getActionBetType(action);
                edge["bet_type"] = betTypeToString(bet_type);
                edge["bet_size"] = parent_node->getActionBetSize(action);
                edge["bet_size_bb"] = parent_node->getActionBetSizeInBB(action);
            }
            
            edges_by_labels[label_key].push_back(edge);
        }
    }
    
    // Write edges in batches
    for (const auto& [label_key, edges] : edges_by_labels) {
        size_t arrow_pos = label_key.find("->");
        string source_label = label_key.substr(0, arrow_pos);
        string target_label = label_key.substr(arrow_pos + 2);
        
        for (size_t batch_start = 0; batch_start < edges.size(); batch_start += batch_size_) {
            size_t batch_end = min(batch_start + batch_size_, edges.size());
            
            json edges_data = json::array();
            for (size_t i = batch_start; i < batch_end; ++i) {
                edges_data.push_back(edges[i]);
            }
            
            string cypher = "UNWIND $edges AS edge "
                           "MATCH (source:" + source_label + " {round_id: $round_id, node_id: edge.source_id}) "
                           "MATCH (target:" + target_label + " {round_id: $round_id, node_id: edge.target_id}) "
                           "CREATE (source)-[r:" + relationship_type_ + "]->(target) "
                           "SET r = edge {.action, .action_string, .bet_type, .bet_size, .bet_size_bb}";
            
            json parameters = {{"edges", edges_data}, {"round_id", current_round_id_}};
            auto response = executeCypher(cypher, parameters);
            checkResponse(response, "writeEdges " + label_key + " batch " + 
                         to_string(batch_start) + "-" + to_string(batch_end));
        }
    }
}

json Neo4jTraversalWriter::createNodeProperties(size_t node_id) const {
    shared_ptr<const PokerRoundNode> node = traversal_.getNode(node_id);
    const RoundView& view = node->getRoundView();
    
    json props;
    props["round_id"] = current_round_id_;
    props["node_id"] = node_id;
    props["type"] = node->getTypeString();
    props["representation"] = node->toString();
    
    // Stage and game state info
    props["stage"] = stageToString(view.getCurrentStage());
    props["stacks"] = view.getPlayerStacks();
    props["bets"] = view.getPlayerBets();
    props["pot"] = view.getTotalPot();
    props["folded"] = view.havePlayersFolded();
    
    GameNode::Type type = node->getType();
    
    if (type != GameNode::Type::Terminal) {
        const auto& legal_actions = node->getLegalActions();
        props["n_children"] = legal_actions.size();
        props["actions"] = legal_actions;
    }
    
    if (type == GameNode::Type::Terminal) {
        props["utilities"] = node->getTerminalUtilities();
        
    } else if (type == GameNode::Type::Decision) {
        props["current_player"] = node->getCurrentPlayer();
        props["info_set"] = node->getInfoSetKeyString();
        
    } else if (type == GameNode::Type::Chance) {
        props["probabilities"] = node->getChanceProbabilities();
    }
    
    // Parent info
    if (node_id > 0) {
        auto [parent_id, action] = traversal_.getParentAndAction(node_id);
        props["parent_id"] = parent_id;
        props["parent_action"] = action;
    }
    
    return props;
}

CurlConnector::Response Neo4jTraversalWriter::executeCypher(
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

void Neo4jTraversalWriter::checkResponse(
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
