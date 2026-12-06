#pragma once

#include <functional>
#include <string>
#include <vector>

namespace editroom {

class WasapiOutput {
public:
    using Mix = std::function<void(float* stereo, int frames, double& clock)>;
    bool start(Mix mix, std::string* error = nullptr);
    void stop();
    bool running() const { return running_; }
    double clock() const { return clock_; }

private:
    bool running_ = false;
    double clock_ = 0;
    Mix mix_;
    void* thread_ = nullptr;
    void* stopEvent_ = nullptr;
};

}  // namespace editroom
