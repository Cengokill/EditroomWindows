#include "present/GpuCompositor.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#include <fstream>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace editroom {
namespace {

std::string shaderPath() {
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string file(path);
    auto slash = file.find_last_of("\\/");
    if (slash != std::string::npos) file.resize(slash + 1);
    return file + "Composite.hlsl";
}

}  // namespace

struct GpuCompositor::Impl {
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGISwapChain* swap = nullptr;
    ID3D11RenderTargetView* target = nullptr;
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    ID3D11SamplerState* sampler = nullptr;
    ID3D11Buffer* constants = nullptr;
    ID3D11BlendState* blend = nullptr;
    int width = 16, height = 16;
    ~Impl() {
        if (blend) blend->Release();
        if (constants) constants->Release();
        if (sampler) sampler->Release();
        if (ps) ps->Release();
        if (vs) vs->Release();
        if (target) target->Release();
        if (swap) swap->Release();
        if (context) context->Release();
        if (device) device->Release();
    }
};

GpuCompositor::GpuCompositor() : impl_(new Impl) {}
GpuCompositor::~GpuCompositor() { delete impl_; }
ID3D11Device* GpuCompositor::device() const { return impl_->device; }

bool GpuCompositor::init(void* hwnd, int width, int height, std::string* error) {
    impl_->width = std::max(2, width);
    impl_->height = std::max(2, height);
    D3D_FEATURE_LEVEL level;
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, &impl_->device, &level, &impl_->context);
    if (FAILED(hr)) hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, &impl_->device, &level, &impl_->context);
    if (FAILED(hr)) {
        if (error) *error = "no Direct3D device";
        return false;
    }
    if (hwnd) {
        IDXGIDevice* dxgiDevice = nullptr;
        impl_->device->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDevice);
        IDXGIAdapter* adapter = nullptr;
        dxgiDevice->GetAdapter(&adapter);
        IDXGIFactory* factory = nullptr;
        adapter->GetParent(__uuidof(IDXGIFactory), (void**)&factory);
        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferCount = 2;
        desc.BufferDesc.Width = impl_->width;
        desc.BufferDesc.Height = impl_->height;
        desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.OutputWindow = (HWND)hwnd;
        desc.SampleDesc.Count = 1;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        hr = factory->CreateSwapChain(impl_->device, &desc, &impl_->swap);
        factory->Release();
        adapter->Release();
        dxgiDevice->Release();
        if (FAILED(hr)) {
            if (error) *error = "swap chain failed";
            return false;
        }
        ID3D11Texture2D* back = nullptr;
        impl_->swap->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&back);
        impl_->device->CreateRenderTargetView(back, nullptr, &impl_->target);
        back->Release();
    }
    std::ifstream in(shaderPath(), std::ios::binary);
    std::string source((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (source.empty()) source = "float4 psMain() : SV_Target { return float4(0,0,0,1); }";
    ID3DBlob* vsBlob = nullptr;
    ID3DBlob* psBlob = nullptr;
    ID3DBlob* errors = nullptr;
    D3DCompile(source.c_str(), source.size(), nullptr, nullptr, nullptr, "vsMain", "vs_5_0", 0, 0, &vsBlob, &errors);
    if (errors) errors->Release();
    errors = nullptr;
    D3DCompile(source.c_str(), source.size(), nullptr, nullptr, nullptr, "psMain", "ps_5_0", 0, 0, &psBlob, &errors);
    if (vsBlob) impl_->device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &impl_->vs);
    if (psBlob) impl_->device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &impl_->ps);
    if (vsBlob) vsBlob->Release();
    if (psBlob) psBlob->Release();
    if (errors) errors->Release();
    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = samp.AddressV = samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    impl_->device->CreateSamplerState(&samp, &impl_->sampler);
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = 16;
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    impl_->device->CreateBuffer(&bd, nullptr, &impl_->constants);
    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0].BlendEnable = TRUE;
    blend.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    impl_->device->CreateBlendState(&blend, &impl_->blend);
    return impl_->ps != nullptr;
}

bool GpuCompositor::draw(ID3D11Texture2D* source, int, float opacity, float wipe, const std::vector<float>* lut, int lutSize) {
    if (!impl_->context || !source || !impl_->ps) return false;
    D3D11_TEXTURE2D_DESC desc{};
    source->GetDesc(&desc);
    D3D11_SHADER_RESOURCE_VIEW_DESC srvd{};
    srvd.Format = desc.Format;
    srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvd.Texture2D.MipLevels = 1;
    ID3D11ShaderResourceView* srv = nullptr;
    if (FAILED(impl_->device->CreateShaderResourceView(source, &srvd, &srv))) return false;
    ID3D11ShaderResourceView* lutSrv = nullptr;
    ID3D11Texture3D* lutTex = nullptr;
    if (lut && lutSize >= 2) {
        D3D11_TEXTURE3D_DESC td{};
        td.Width = td.Height = td.Depth = lutSize;
        td.MipLevels = 1;
        td.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = lut->data();
        data.SysMemPitch = lutSize * 4 * sizeof(float);
        data.SysMemSlicePitch = data.SysMemPitch * lutSize;
        if (SUCCEEDED(impl_->device->CreateTexture3D(&td, &data, &lutTex))) {
            D3D11_SHADER_RESOURCE_VIEW_DESC ld{};
            ld.Format = td.Format;
            ld.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
            ld.Texture3D.MipLevels = 1;
            impl_->device->CreateShaderResourceView(lutTex, &ld, &lutSrv);
        }
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(impl_->context->Map(impl_->constants, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        float* p = (float*)mapped.pData;
        p[0] = opacity;
        p[1] = wipe;
        p[2] = lutSrv ? 1.f : 0.f;
        p[3] = 0;
        impl_->context->Unmap(impl_->constants, 0);
    }
    ID3D11RenderTargetView* view = impl_->target;
    ID3D11Texture2D* offscreen = nullptr;
    ID3D11RenderTargetView* offView = nullptr;
    if (!view) {
        D3D11_TEXTURE2D_DESC od{};
        od.Width = impl_->width;
        od.Height = impl_->height;
        od.MipLevels = 1;
        od.ArraySize = 1;
        od.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        od.SampleDesc.Count = 1;
        od.BindFlags = D3D11_BIND_RENDER_TARGET;
        impl_->device->CreateTexture2D(&od, nullptr, &offscreen);
        impl_->device->CreateRenderTargetView(offscreen, nullptr, &offView);
        view = offView;
    }
    float clear[4] = {0, 0, 0, 1};
    impl_->context->OMSetRenderTargets(1, &view, nullptr);
    impl_->context->ClearRenderTargetView(view, clear);
    D3D11_VIEWPORT vp{0, 0, (float)impl_->width, (float)impl_->height, 0, 1};
    impl_->context->RSSetViewports(1, &vp);
    impl_->context->OMSetBlendState(impl_->blend, nullptr, 0xFFFFFFFF);
    impl_->context->VSSetShader(impl_->vs, nullptr, 0);
    impl_->context->PSSetShader(impl_->ps, nullptr, 0);
    impl_->context->PSSetSamplers(0, 1, &impl_->sampler);
    impl_->context->PSSetConstantBuffers(0, 1, &impl_->constants);
    ID3D11ShaderResourceView* views[2] = {srv, lutSrv};
    impl_->context->PSSetShaderResources(0, 2, views);
    impl_->context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    impl_->context->Draw(3, 0);
    if (impl_->swap) impl_->swap->Present(1, 0);
    ID3D11ShaderResourceView* none[2] = {};
    impl_->context->PSSetShaderResources(0, 2, none);
    if (srv) srv->Release();
    if (lutSrv) lutSrv->Release();
    if (lutTex) lutTex->Release();
    if (offView) offView->Release();
    if (offscreen) offscreen->Release();
    return true;
}

bool GpuCompositor::uploadAndDraw(const Frame& frame, float opacity) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = frame.width;
    desc.Height = frame.height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = frame.rgba.data();
    data.SysMemPitch = frame.width * 4;
    ID3D11Texture2D* tex = nullptr;
    if (FAILED(impl_->device->CreateTexture2D(&desc, &data, &tex))) return false;
    bool ok = draw(tex, 0, opacity, 1, nullptr, 0);
    tex->Release();
    return ok;
}

Frame GpuCompositor::readback() {
    ++cpuReadbacks_;
    return {};
}

void GpuCompositor::resize(int width, int height) {
    impl_->width = std::max(2, width);
    impl_->height = std::max(2, height);
}

}  // namespace editroom
