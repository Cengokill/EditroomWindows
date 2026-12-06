#include "core/Captions.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace editroom {

std::vector<CaptionBlock> layoutCaptions(const std::vector<TranscriptWord>& words) {
    std::vector<CaptionBlock> blocks;
    std::vector<TranscriptWord> run;
    auto flush = [&] {
        if (run.empty()) return;
        const int maxChars = 26;
        const double maxSeconds = 2.6;
        int total = 0;
        std::vector<int> ends;
        for (size_t i = 0; i < run.size(); ++i) {
            total += (int)run[i].text.size() + (i ? 1 : 0);
            ends.push_back(total);
        }
        int byChars = (int)std::ceil(double(total) / maxChars);
        int byTime = (int)std::ceil((run.back().end - run.front().start) / maxSeconds);
        int n = std::min((int)run.size(), std::max(1, std::max(byChars, byTime)));
        std::vector<int> cuts;
        if (n > 1) {
            int from = 0;
            for (int k = 1; k < n; ++k) {
                double target = double(total) * k / n;
                int best = -1;
                double bestScore = 1e300;
                for (int i = from; i <= (int)run.size() - (n - k) - 1; ++i) {
                    if (run[i].start == run[i + 1].start) continue;
                    double score = std::abs(ends[i] - target);
                    if (!run[i].text.empty() && run[i].text.back() == ',') score -= 6;
                    if (score < bestScore) {
                        bestScore = score;
                        best = i;
                    }
                }
                if (best < 0) break;
                cuts.push_back(best);
                from = best + 1;
            }
        }
        cuts.push_back((int)run.size() - 1);
        int start = 0;
        for (int c : cuts) {
            CaptionBlock block;
            block.start = run[start].start;
            block.end = run[c].end;
            for (int i = start; i <= c; ++i) block.words.push_back(run[i]);
            blocks.push_back(block);
            start = c + 1;
        }
        run.clear();
    };
    for (size_t i = 0; i < words.size(); ++i) {
        if (!run.empty() && words[i].start - run.back().end >= 0.5) flush();
        run.push_back(words[i]);
    }
    flush();
    return blocks;
}

}  // namespace editroom
