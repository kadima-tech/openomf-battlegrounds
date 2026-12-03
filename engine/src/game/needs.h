// Item seeking (needs.cpp): the computer fighters' rule for running to an item.
#pragma once

#include <vector>

#include "game/runtime.h"

namespace game {

// Deviation (by request, PLACEHOLDERS "Computer fighters and items"): BStandardPilot.AttemptPowerup
// rolls for an item every AI tick whatever is going on, so computer fighters broke off fights to run
// for one, mostly with the enemy 10 to 30 units away. A fighter with an enemy fighter within
// kCloseFight (melee) neither rolls for an item (PowerupLikelihood 0) nor picks one
// (FindPowerupToAquire: none); out of melee it does as the original.
constexpr float kCloseFight = 60;

// An enemy of o (World::enemy_fighter: not itself, nor on its team) among fighters, in the scene
// and not destroyed, closer than range.
bool enemy_within(const GameObject &o, const std::vector<GameObject *> &fighters, float range);

}  // namespace game
