#pragma once

// [Get Game]: a game from its git address into a new folder, in steps that each stay when the next one is stopped, so asking again goes on:
//   1. the newest version of the main branch   2. its files   3. the big files (Git LFS, one by one)   4. the history and the other branches
// (`git clone` is one step and throws everything away when it ends early.) git can't go on inside a step: steps 1 and 4 begin again.
// No window, no SDL: git runs through Runners, like Sync.
#include "Sync.h"

#include <functional>
#include <string>

namespace mkmanager {

enum class GetState {
    Done,
    Stopped,     // asked to stop: getGame with the same address and folder goes on
    LoginNeeded, // a private repository (the first step: nothing was left behind)
    Failed,      // detail says why
};
struct GetResult {
    GetState state = GetState::Failed;
    std::string detail;
};
struct GetHooks {
    Runner run;                    // short steps on this PC, never cut off
    Runner runLong;                // steps that go over the network: ended when a stop is asked for. Blank: run
    std::function<bool()> stopped; // a stop was asked for
};

// The address of a game whose getting into this folder isn't finished; blank when there is none
std::string unfinishedGet(const std::string& destination);
// destination: a folder that doesn't exist, is empty, or holds an unfinished get of the same address
GetResult getGame(const std::string& address, const std::string& destination, const GetHooks& hooks);
// The game has all it needs (its engine too): from now on the folder is an ordinary one
void finishGet(const std::string& destination);

} // namespace mkmanager
