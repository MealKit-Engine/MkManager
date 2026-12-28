#include "SelfUpdate.h"

#include "Catalog.h"

#include <mkcontract/Files.h>

namespace mkmanager {

std::string managerFolder() { return mkcontract::joinPath(userDirectory(), "manager"); }

StagedUpdate stagedUpdate(const std::string& folder) {
    const std::string ready = mkcontract::joinPath(mkcontract::joinPath(folder, ".update"), "ready.txt");
    if (!mkcontract::pathExists(ready)) return {};
    return {mkcontract::readKey(ready, "version"), mkcontract::readKey(ready, "preview") == "1"};
}

bool shouldApply(const StagedUpdate& staged, const std::string& current, const UpdateChoice& choice) {
    return choice.automatic && !staged.version.empty() && versionLess(current, staged.version) && staged.version != choice.failed &&
           (choice.previews || !staged.preview);
}

bool shouldStage(const std::string& offered, const StagedUpdate& staged, const std::string& current, const UpdateChoice& choice) {
    return choice.automatic && !offered.empty() && versionLess(current, offered) && offered != staged.version && offered != choice.failed;
}

} // namespace mkmanager
