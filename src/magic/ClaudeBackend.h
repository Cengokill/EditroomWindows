#pragma once

#include "core/Project.h"
#include "magic/LocalMagic.h"

#include <string>
#include <vector>

namespace editroom {

// Magic through Claude Code: the project is described to Claude, which answers with a list of edits.
struct ClaudeRequest {
    std::string brief;          // what is sent to Claude
    std::vector<Uuid> clipIds;   // c1, c2... in the brief map to these
    std::vector<Uuid> assetIds;  // m1, m2... (library items)
};

ClaudeRequest buildClaudeRequest(const Project& project, const std::vector<Uuid>& selection, double playhead, const std::string& request);
// Applies the edits in Claude's answer (the JSON printed by `claude -p --output-format json`).
MagicResult applyClaudeAnswer(Project& project, const ClaudeRequest& request, const std::string& cliOutput);

}  // namespace editroom
