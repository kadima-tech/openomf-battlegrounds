// The computer fighters' item rule (game/needs.h), on fighters made in the test, without game data.
#include <cstdio>
#include <vector>

#include "game/needs.h"

namespace {

int failures = 0;
void check(bool ok, const char *what) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) ++failures;
}

game::GameObject fighter_at(float x, int32_t team = -1) {
	game::GameObject f;
	f.local.t = {x, 0, 0};
	f.team = team;
	return f;
}

}  // namespace

int main() {
	using game::enemy_within;
	using game::kCloseFight;
	game::GameObject me = fighter_at(0, 1);

	game::GameObject enemy = fighter_at(30, 2);
	check(enemy_within(me, {&me, &enemy}, kCloseFight), "an enemy 30 away is in melee: no item runs");
	check(!enemy_within(me, {&me}, kCloseFight), "only itself: items as the original");

	game::GameObject far = fighter_at(kCloseFight + 1, 2);
	check(!enemy_within(me, {&me, &far}, kCloseFight), "an enemy just beyond the range: items as the original");
	game::GameObject edge = fighter_at(kCloseFight, 2);
	check(!enemy_within(me, {&me, &edge}, kCloseFight), "an enemy exactly at the range is not closer than it");

	game::GameObject mate = fighter_at(10, 1);
	check(!enemy_within(me, {&me, &mate}, kCloseFight), "a teammate close by: items as the original");
	game::GameObject loner = fighter_at(0);  // no team: everyone else is an enemy
	game::GameObject other = fighter_at(10);
	check(enemy_within(loner, {&loner, &other}, kCloseFight), "no teams: another fighter close by is an enemy");

	game::GameObject dead = fighter_at(10, 2);
	dead.destroyed_seq = 1;
	check(!enemy_within(me, {&me, &dead}, kCloseFight), "a destroyed enemy close by: items as the original");
	game::GameObject gone = fighter_at(10, 2);
	gone.removed = true;
	check(!enemy_within(me, {&me, &gone}, kCloseFight), "an enemy out of the scene: items as the original");

	check(enemy_within(me, {&me, &mate, &dead, &far, &enemy}, kCloseFight), "one close enemy among others is enough");

	printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
	return failures != 0;
}
