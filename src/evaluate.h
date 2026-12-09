#pragma once
#include "position.h"

namespace berkelium {

// Handcrafted tapered evaluation (Phase 3): material + piece-square tables
// blended between middlegame and endgame by game phase, plus a bishop-pair
// bonus. Replaced by NNUE in Phase 5; the interface stays the same.
//
// Returns centipawns relative to the side to move (positive = side to move
// is better), which is what negamax search wants.
Value evaluate(const Position& pos);

// Material values (middlegame), also used for MVV-LVA move ordering.
inline constexpr Value PIECE_VALUE[PIECE_TYPE_NB] = {0, 82, 337, 365, 477, 1025, 0};

// K vs K, K+minor vs K, and K+B vs K+B with bishops on the same colour.
bool insufficient_material(const Position& pos);

}  // namespace berkelium
