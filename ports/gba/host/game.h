#pragma once
// Set by CMake for each game: the SHA-1 of the ROM its code was made from, and the IPS (in app_dir) that turns the
// player's own ROM into that one, if there is one.
#ifndef GAME_IPS
#define GAME_IPS ""
#endif
#include <vector>
// Keys pressed for the player when the game starts afresh (a game that asks for its language each time): from
// boot-<language>.keys in app_dir, lines of "frame keys(hex)", the last one hands over to the player.
struct BootKey { int frame, keys; };
extern std::vector<BootKey> game_boot_keys;
