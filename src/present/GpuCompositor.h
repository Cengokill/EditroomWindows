#pragma once

#include "core/ColorMath.h"

#include <string>
#include <vector>

struct ID3D11Device;
struct ID3D11Texture2D;

namespace editroom {

class GpuCompositor {
public:
    GpuCompositor();
    ~GpuCompositor();
    bool init(void* hwnd, int width, int height, std::string* error = nullptr);
    ID3D11Device* device() const;
    bool draw(ID3D11Texture2D* source, int subresource, float opacity, float wipe, const std::vector<float>* lut, int lutSize);
    bool uploadAndDraw(const Frame& frame, float opacity);
    Frame readback();
    int cpuReadbacks() const { return cpuReadbacks_; }
    void resize(int width, int height);

private:
    struct Impl;
    Impl* impl_ = nullptr;
    int cpuReadbacks_ = 0;
};

}  // namespace editroom
