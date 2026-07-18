#pragma once

#include <cassert>
#include <cstdint>
#include <immintrin.h>
#include <span>
#include <stdexcept>
#include <vector>

using namespace std;

/** Compact alive-player indexing: table `player_idx` -> dense `alive_idx` */


class LivePlayersIdx {
public:
    using mask_t = std::uint32_t;
    static constexpr uint8_t kMaxPlayers = 32;
    // ---- construction ----------------------------------------------------
 
    constexpr LivePlayersIdx() = default;
 
    constexpr LivePlayersIdx(uint8_t n_players, mask_t alive_mask) noexcept : 
        mask_(alive_mask & fullMask(n_players)),
        n_players_(n_players) 
    {
        assert(n_players >= 1 && n_players <= kMaxPlayers);
    }
 
    constexpr LivePlayersIdx(uint8_t n_players, const vector<int>& dead_players) noexcept : 
        mask_(maskFromDead(n_players, dead_players)),
        n_players_(n_players) 
    {
    }

    // ---- queries -----------------------------------------------------------
 
    constexpr int    nPlayers()  const noexcept { return n_players_; }
    constexpr mask_t aliveMask() const noexcept { return mask_; }
 
    constexpr bool isAlive(int player_idx) const noexcept {
        assert(player_idx >= 0 && player_idx < n_players_);
        return (mask_ >> player_idx) & 1u;
    }
    constexpr bool isDead(int player_idx) const noexcept {
        return !isAlive(player_idx);
    }
 
    constexpr uint8_t nAlive() const noexcept { return std::popcount(mask_); }
    constexpr uint8_t nDead()  const noexcept { return n_players_ - nAlive(); }
 
    /// Sparse seat index -> dense alive index (rank).
    constexpr int aIdx(int seat_idx) const noexcept {
        assert(isAlive(seat_idx));
        // count the number of 1 bits in the mask up to the seat_idx
        // first_seats_mask = (mask_t{1} << seat_idx) - 1u;
        return std::popcount(mask_ & ((mask_t{1} << seat_idx) - 1u));
    }
 
    /// Dense alive index -> sparse seat index (select).
    constexpr int sIdx(int alive_idx) const noexcept {
        assert(alive_idx >= 0 && alive_idx < nAlive());

        // mask is the current bits for alive players
        // _pdep_u32 scatters low bits of source according to mask where mask bit is 1
        // source is just bit 1 at the position of the alive_idx
        // we consider the position of the bit 1 with ordinal number "alive_idx" in the mask
        // we do it by depositing bit 1 at the position of the "alive_idx"-th bit 1 in the mask
        // (_pdep_u32 would deposit zeros to the position of other bit 1s in the mask, as the first argument has only 1 bit 1)
        // this bit's actual position is the seat of the "alive_idx"'s player
        // _pdep_u32 gets us value with single bit 1 at the position of the "alive_idx"'s player seat 
        // then we just count zeros before that bit to get the seat index
        return std::countr_zero(_pdep_u32(mask_t{1} << alive_idx, mask_));
    }
 
    constexpr bool operator==(const LivePlayersIdx&) const = default;
 
private:
    static constexpr mask_t fullMask(uint8_t n_players) noexcept {
        assert(n_players >= 1 && n_players <= kMaxPlayers);
        return ~mask_t{0} >> (kMaxPlayers - n_players);
    }

    static constexpr mask_t maskFromDead(uint8_t n_players,
        const std::vector<int>& dead_players) noexcept {
        mask_t m = fullMask(n_players);
        for (uint8_t s : dead_players) {
            assert(s < n_players);
            m &= ~(mask_t{1} << s); // clear the bit at the position of the dead player
        }
        return m;
    }

    mask_t mask_ = 0;
    uint8_t n_players_ = 0;
};