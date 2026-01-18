#pragma once

#include "neo4j/neo4j.h"
#include "traversal/graph_traversal.h"
#include "solver/round_node.h"
#include "hand_data/stage.h"
#include <string>

using namespace std;

/**
 * @class Neo4jTraversalWriter
 * @brief Writes a game tree traversal to a Neo4j database.
 * 
 * This class takes a GraphTraversal and writes all nodes and edges
 * to Neo4j using the CurlConnector for HTTP communication.
 * 
 * Works with both PokerRoundNode directly and wrapped nodes like
 * MonteCarloWrap<PokerRoundNode> - the underlying PokerRoundNode
 * is automatically extracted when needed.
 * 
 * Each round is rooted at a RoundStart node with an auto-incrementing round_id.
 * Node labels are: RoundStart, Chance, Terminal, Player0, Player1, etc.
 * 
 * Node properties include:
 * - stage: "Preflop", "Flop", "Turn", "River", "Showdown"
 * - stacks: array of player stack sizes
 * - bets: array of current stage bets
 * - pot: total pot size
 * - folded: array of booleans for folded players
 * 
 * @tparam T The node type (PokerRoundNode or a wrapper like MonteCarloWrap<PokerRoundNode>)
 */
template<typename T>
class Neo4jTraversalWriter {
public:
    /**
     * @brief Constructs a Neo4jTraversalWriter.
     * @param traversal Reference to the GraphTraversal to write
     */
    explicit Neo4jTraversalWriter(const GraphTraversal<T>& traversal);

    // ---- Connection Configuration ----
    
    /**
     * @brief Sets the Neo4j HTTP API URL.
     * @param url The Neo4j transaction endpoint (e.g., "http://localhost:7474/db/neo4j/tx/commit")
     */
    void setUrl(const string& url);

    /**
     * @brief Sets basic authentication credentials.
     * @param user Username
     * @param password Password
     */
    void setAuth(const string& user, const string& password);

    /**
     * @brief Sets the batch size for writing nodes/edges.
     * @param batch_size Number of items per batch (default: 1000)
     */
    void setBatchSize(size_t batch_size);

    /**
     * @brief Sets the relationship type for edges in Neo4j.
     * @param type The Neo4j relationship type (default: "ACTION")
     */
    void setRelationshipType(const string& type);

    // ---- Write Operations ----

    /**
     * @brief Writes the entire graph to Neo4j as a new round.
     * @return The round_id of the newly created round
     * @throws runtime_error if the write fails
     */
    size_t write();

    /**
     * @brief Gets the next available round_id.
     * @return The next round_id (max existing + 1, or 1 if none exist)
     */
    size_t getNextRoundId();

    /**
     * @brief Deletes a specific round by its round_id.
     * @param round_id The round to delete
     * @throws runtime_error if the operation fails
     */
    void deleteRound(size_t round_id);

    /**
     * @brief Clears all rounds from the database.
     * @throws runtime_error if the operation fails
     */
    void clearAllRounds();

private:
    const GraphTraversal<T>& traversal_;
    CurlConnector connector_;
    
    string url_;
    string relationship_type_ = "Action";
    size_t batch_size_ = 1000;
    size_t current_round_id_ = 0;

    /**
     * @brief Extracts the underlying PokerRoundNode from a node.
     * 
     * If T has a getWrappedNode() method (e.g., MonteCarloWrap), 
     * recursively unwraps to get the PokerRoundNode.
     * Otherwise, returns the node directly.
     */
    static shared_ptr<const PokerRoundNode> getPokerNode(shared_ptr<const T> node);

    void createIndexes();
    void writeRoundStartNode();
    void writeNodes();
    void writeEdges();

    /**
     * @brief Gets the label for a node based on its type.
     * @param node The PokerRoundNode
     * @return Label string: "Chance", "Terminal", or "Player0", "Player1", etc.
     */
    string getNodeLabel(shared_ptr<const PokerRoundNode> node) const;

    json createNodeProperties(size_t node_id) const;
    
    CurlConnector::Response executeCypher(const string& cypher, const json& parameters = json::object());
    
    void checkResponse(const CurlConnector::Response& response, const string& operation);
};

#include "neo4j/neo4j_traversal.hpp"
