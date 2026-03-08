#include "solver/infoset_data/hash_action_key.h"
#include "solver/infoset_data/hash_utils.h"



array<byte, 4> intToBytes(int value) {
    return {
        static_cast<byte>(value & 0xFF),
        static_cast<byte>((value >> 8) & 0xFF),
        static_cast<byte>((value >> 16) & 0xFF),
        static_cast<byte>((value >> 24) & 0xFF)
    };
}

int bytesToInt(const array<byte, 4>& bytes) {
    return (int(bytes[0])
         | (int(bytes[1]) << 8)
         | (int(bytes[2]) << 16) 
         | (int(bytes[3]) << 24));
}


size_t HashActionKey::getHash() const {
    size_t hash = 0;

    int n_players = action_history_.size();
    hash = HashUtils::hashCombineWithValue<int>(hash, n_players);
    for (const OnePlayerRoundActions& player_round_actions : action_history_) {
        // hash_combine_int(hash, player_round_actions.size());  // always 4
        for (const OnePlayerStreetActions& player_street_actions : player_round_actions) {
            hash = HashUtils::hashCombineWithVector<int>(hash, player_street_actions);
        }
    }
    return hash;
}


HashActionKey::HashActionKey(
    const AllPlayersRoundActions& actions
) : action_history_(actions) {
}


bool HashActionKey::operator==(const HashActionKey& other) const {
    return action_history_ == other.action_history_;
}