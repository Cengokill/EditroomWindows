#include "audio/WasapiOutput.h"

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <windows.h>

#include <thread>

namespace editroom {

bool WasapiOutput::start(Mix mix, std::string* error) {
    stop();
    mix_ = std::move(mix);
    IMMDeviceEnumerator* enumerator = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&enumerator))) {
        if (error) *error = "no audio device";
        return false;
    }
    IMMDevice* device = nullptr;
    enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
    enumerator->Release();
    if (!device) {
        if (error) *error = "no audio device";
        return false;
    }
    IAudioClient* client = nullptr;
    device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&client);
    device->Release();
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = 2;
    format.nSamplesPerSec = 48000;
    format.wBitsPerSample = 32;
    format.nBlockAlign = 8;
    format.nAvgBytesPerSec = 48000 * 8;
    if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0, &format, nullptr))) {
        client->Release();
        if (error) *error = "audio device failed";
        return false;
    }
    IAudioRenderClient* render = nullptr;
    client->GetService(__uuidof(IAudioRenderClient), (void**)&render);
    UINT32 buffer = 0;
    client->GetBufferSize(&buffer);
    client->Start();
    running_ = true;
    stopEvent_ = CreateEvent(nullptr, TRUE, FALSE, nullptr);
    thread_ = new std::thread([this, client, render, buffer] {
        while (WaitForSingleObject((HANDLE)stopEvent_, 0) == WAIT_TIMEOUT) {
            UINT32 padding = 0;
            client->GetCurrentPadding(&padding);
            UINT32 need = buffer - padding;
            if (need == 0) {
                Sleep(5);
                continue;
            }
            BYTE* data = nullptr;
            if (FAILED(render->GetBuffer(need, &data))) break;
            mix_(reinterpret_cast<float*>(data), (int)need, clock_);
            render->ReleaseBuffer(need, 0);
        }
        client->Stop();
        render->Release();
        client->Release();
    });
    return true;
}

void WasapiOutput::stop() {
    if (stopEvent_) SetEvent((HANDLE)stopEvent_);
    if (thread_) {
        auto* thread = static_cast<std::thread*>(thread_);
        if (thread->joinable()) thread->join();
        delete thread;
        thread_ = nullptr;
    }
    if (stopEvent_) {
        CloseHandle((HANDLE)stopEvent_);
        stopEvent_ = nullptr;
    }
    running_ = false;
}

}  // namespace editroom
