#pragma once

#include <string>
#include <vector>

namespace editroom {

struct TranscriptWord {
    double start = 0, end = 0;
    std::string text;
};

struct CaptionBlock {
    double start = 0, end = 0;
    std::vector<TranscriptWord> words;
    std::string text() const {
        std::string s;
        for (size_t i = 0; i < words.size(); ++i) {
            if (i) s += ' ';
            s += words[i].text;
        }
        return s;
    }
};

std::vector<CaptionBlock> layoutCaptions(const std::vector<TranscriptWord>& words);

}  // namespace editroom
