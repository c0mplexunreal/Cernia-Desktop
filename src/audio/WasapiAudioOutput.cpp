#include "audio/WasapiAudioOutput.h"

#include <windows.h>
#include <initguid.h>
#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <propsys.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>

namespace cernia::audio {
namespace {

constexpr size_t kMinLookaheadFrames = (WasapiAudioOutput::kSampleRate * 150) / 1000;

std::string wideToUtf8(const wchar_t* wstr) {
    if (!wstr || !wstr[0]) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) return {};
    std::string out(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

struct ScopedCom {
    bool initialized = false;
    explicit ScopedCom(DWORD mode) {
        const HRESULT hr = CoInitializeEx(nullptr, mode);
        initialized = (hr == S_OK || hr == S_FALSE);
    }
    ~ScopedCom() {
        if (initialized) {
            CoUninitialize();
        }
    }
};

struct ScopedHandle {
    HANDLE handle = nullptr;
    explicit ScopedHandle(HANDLE h = nullptr) : handle(h) {}
    ~ScopedHandle() {
        if (handle) CloseHandle(handle);
    }
    void reset(HANDLE h = nullptr) {
        if (handle) CloseHandle(handle);
        handle = h;
    }
    ScopedHandle(const ScopedHandle&) = delete;
    ScopedHandle& operator=(const ScopedHandle&) = delete;
};

}

WasapiAudioOutput::~WasapiAudioOutput() {
    shutdown();
}

std::string WasapiAudioOutput::backendName() const {
    std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(infoMutex_));
    return deviceName_;
}

bool WasapiAudioOutput::initialize() {
    if (initialized_.load()) {
        return true;
    }

    ScopedCom com(COINIT_MULTITHREADED);
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) {
        return false;
    }

    Microsoft::WRL::ComPtr<IMMDevice> device;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device))) {
        std::lock_guard<std::mutex> lock(infoMutex_);
        deviceName_ = "WASAPI (No audio device)";
        return false;
    }

    std::string friendly = "Default Device";
    Microsoft::WRL::ComPtr<IPropertyStore> props;
    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &props))) {
        PROPVARIANT varName;
        PropVariantInit(&varName);
        if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &varName)) && varName.vt == VT_LPWSTR) {
            const std::string utf8 = wideToUtf8(varName.pwszVal);
            if (!utf8.empty()) friendly = utf8;
        }
        PropVariantClear(&varName);
    }

    {
        std::lock_guard<std::mutex> lock(infoMutex_);
        deviceName_ = "WASAPI - " + friendly + " (48 kHz)";
    }

    deviceLost_.store(false);
    initialized_.store(true);
    return true;
}

void WasapiAudioOutput::shutdown() {
    stopAndFlush();
    initialized_.store(false);
}

bool WasapiAudioOutput::isInitialized() const {
    return initialized_.load();
}

bool WasapiAudioOutput::start() {
    if (!initialized_.load()) {
        if (!initialize()) {
            return false;
        }
    }
    stopAndFlush();

    stopping_.store(false);
    deviceLost_.store(false);
    playedFrames_.store(0);
    submittedFrames_.store(0);
    paddingFrames_.store(0);

    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ev) {
        return false;
    }
    stopEvent_ = ev;
    running_.store(true, std::memory_order_release);
    renderThread_ = std::thread(&WasapiAudioOutput::renderLoop, this);
    return true;
}

void WasapiAudioOutput::stopAndFlush() {
    stopping_.store(true, std::memory_order_release);
    running_.store(false, std::memory_order_release);
    if (stopEvent_) {
        SetEvent(static_cast<HANDLE>(stopEvent_));
    }
    ringNotFullCv_.notify_all();

    if (renderThread_.joinable()) {
        renderThread_.join();
    }

    if (stopEvent_) {
        CloseHandle(static_cast<HANDLE>(stopEvent_));
        stopEvent_ = nullptr;
    }

    clearRing();
    playedFrames_.store(0);
    submittedFrames_.store(0);
    paddingFrames_.store(0);
}

void WasapiAudioOutput::setVolume(float volume) {
    volume_.store(std::clamp(volume, 0.0f, 1.0f), std::memory_order_relaxed);
}

void WasapiAudioOutput::setMuted(bool muted) {
    muted_.store(muted, std::memory_order_relaxed);
}

int64_t WasapiAudioOutput::playedMs() const {
    const int64_t submitted = submittedFrames_.load(std::memory_order_acquire);
    const int64_t padding = paddingFrames_.load(std::memory_order_acquire);
    const int64_t actuallyPlayed = std::max<int64_t>(0, submitted - padding);
    return (actuallyPlayed * 1000) / kSampleRate;
}

void WasapiAudioOutput::clearRing() {
    std::lock_guard<std::mutex> lock(ringMutex_);
    readPos_ = 0;
    writePos_ = 0;
    countSamples_ = 0;
    ringNotFullCv_.notify_all();
}

size_t WasapiAudioOutput::bufferedFrames() const {
    std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(ringMutex_));
    return countSamples_ / kChannels;
}

bool WasapiAudioOutput::writePcm(const float* interleavedStereo, size_t frameCount, const std::atomic<bool>& cancelFlag) {
    if (!interleavedStereo || frameCount == 0) {
        return true;
    }

    size_t framesRemaining = frameCount;
    const float* src = interleavedStereo;

    while (framesRemaining > 0) {
        std::unique_lock<std::mutex> lock(ringMutex_);
        ringNotFullCv_.wait(lock, [&]() {
            return stopping_.load(std::memory_order_acquire) ||
                   deviceLost_.load(std::memory_order_acquire) ||
                   cancelFlag.load(std::memory_order_acquire) ||
                   (countSamples_ / kChannels) < maxBufferedFrames_.load(std::memory_order_acquire);
        });

        if (stopping_.load(std::memory_order_acquire) ||
            deviceLost_.load(std::memory_order_acquire) ||
            cancelFlag.load(std::memory_order_acquire)) {
            return false;
        }

        const size_t freeSamples = kRingCapacitySamples - countSamples_;
        const size_t writableFrames = std::min(framesRemaining, freeSamples / kChannels);
        if (writableFrames == 0) {
            continue;
        }

        const size_t samplesToWrite = writableFrames * kChannels;
        const size_t firstChunk = std::min(samplesToWrite, kRingCapacitySamples - writePos_);
        std::memcpy(ring_.data() + writePos_, src, firstChunk * sizeof(float));
        if (samplesToWrite > firstChunk) {
            std::memcpy(ring_.data(), src + firstChunk, (samplesToWrite - firstChunk) * sizeof(float));
        }

        writePos_ = (writePos_ + samplesToWrite) % kRingCapacitySamples;
        countSamples_ += samplesToWrite;
        src += samplesToWrite;
        framesRemaining -= writableFrames;
    }
    return true;
}

size_t WasapiAudioOutput::readRing(float* dst, size_t maxFrames) {
    std::lock_guard<std::mutex> lock(ringMutex_);
    const size_t availFrames = countSamples_ / kChannels;
    const size_t toReadFrames = std::min(maxFrames, availFrames);
    if (toReadFrames == 0) {
        return 0;
    }

    const size_t samplesToRead = toReadFrames * kChannels;
    const size_t firstChunk = std::min(samplesToRead, kRingCapacitySamples - readPos_);
    std::memcpy(dst, ring_.data() + readPos_, firstChunk * sizeof(float));
    if (samplesToRead > firstChunk) {
        std::memcpy(dst + firstChunk, ring_.data(), (samplesToRead - firstChunk) * sizeof(float));
    }

    readPos_ = (readPos_ + samplesToRead) % kRingCapacitySamples;
    countSamples_ -= samplesToRead;
    ringNotFullCv_.notify_one();
    return toReadFrames;
}

void WasapiAudioOutput::renderLoop() {
    ScopedCom com(COINIT_MULTITHREADED);

    DWORD taskIndex = 0;
    HANDLE mmcss = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);

    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator;
    Microsoft::WRL::ComPtr<IMMDevice> device;
    Microsoft::WRL::ComPtr<IAudioClient> audioClient;
    Microsoft::WRL::ComPtr<IAudioRenderClient> renderClient;
    ScopedHandle bufferEvent(CreateEventW(nullptr, FALSE, FALSE, nullptr));

    auto cleanupMmcss = [&]() {
        if (mmcss) {
            AvRevertMmThreadCharacteristics(mmcss);
            mmcss = nullptr;
        }
    };

    if (!bufferEvent.handle ||
        FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator))) ||
        FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
        FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(audioClient.GetAddressOf())))) {
        deviceLost_.store(true, std::memory_order_release);
        ringNotFullCv_.notify_all();
        cleanupMmcss();
        return;
    }

    WAVEFORMATEX wfx{};
    wfx.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    wfx.nChannels = kChannels;
    wfx.nSamplesPerSec = kSampleRate;
    wfx.wBitsPerSample = 32;
    wfx.nBlockAlign = (wfx.nChannels * wfx.wBitsPerSample) / 8;
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;

    constexpr REFERENCE_TIME kBufferDuration = 200000; // 20ms target for fast live mute response
    const DWORD streamFlags =
        AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
        AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
        AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;

    if (FAILED(audioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, streamFlags, kBufferDuration, 0, &wfx, nullptr)) ||
        FAILED(audioClient->SetEventHandle(bufferEvent.handle)) ||
        FAILED(audioClient->GetService(IID_PPV_ARGS(&renderClient)))) {
        deviceLost_.store(true, std::memory_order_release);
        ringNotFullCv_.notify_all();
        cleanupMmcss();
        return;
    }

    UINT32 bufferFrames = 0;
    if (FAILED(audioClient->GetBufferSize(&bufferFrames)) || bufferFrames == 0) {
        deviceLost_.store(true, std::memory_order_release);
        ringNotFullCv_.notify_all();
        cleanupMmcss();
        return;
    }

    // Keep ring threshold strictly above actual hardware buffer to avoid underruns on wireless devices.
    maxBufferedFrames_.store(
        std::max(kMinLookaheadFrames, static_cast<size_t>(bufferFrames) + static_cast<size_t>(kSampleRate / 50)),
        std::memory_order_release);

    if (FAILED(audioClient->Start())) {
        deviceLost_.store(true, std::memory_order_release);
        ringNotFullCv_.notify_all();
        cleanupMmcss();
        return;
    }

    HANDLE waitHandles[2] = { static_cast<HANDLE>(stopEvent_), bufferEvent.handle };

    while (!stopping_.load(std::memory_order_acquire)) {
        const DWORD waitRes = WaitForMultipleObjects(2, waitHandles, FALSE, 100);
        if (waitRes == WAIT_OBJECT_0 || stopping_.load(std::memory_order_acquire)) {
            break;
        }

        UINT32 padding = 0;
        HRESULT hr = audioClient->GetCurrentPadding(&padding);
        if (hr == AUDCLNT_E_DEVICE_INVALIDATED || FAILED(hr)) {
            deviceLost_.store(true, std::memory_order_release);
            ringNotFullCv_.notify_all();
            break;
        }

        paddingFrames_.store(static_cast<int64_t>(padding), std::memory_order_release);
        const UINT32 avail = bufferFrames > padding ? (bufferFrames - padding) : 0;
        if (avail == 0) {
            continue;
        }

        BYTE* rawBuf = nullptr;
        hr = renderClient->GetBuffer(avail, &rawBuf);
        if (hr == AUDCLNT_E_DEVICE_INVALIDATED || FAILED(hr) || !rawBuf) {
            deviceLost_.store(true, std::memory_order_release);
            ringNotFullCv_.notify_all();
            break;
        }

        float* out = reinterpret_cast<float*>(rawBuf);
        const size_t readFrames = readRing(out, avail);
        if (readFrames < avail) {
            std::memset(out + readFrames * kChannels, 0, (avail - readFrames) * kChannels * sizeof(float));
        }

        const bool muted = muted_.load(std::memory_order_relaxed);
        const float gain = muted ? 0.0f : volume_.load(std::memory_order_relaxed);
        if (gain == 0.0f) {
            std::memset(out, 0, avail * kChannels * sizeof(float));
        } else if (gain != 1.0f) {
            const size_t totalSamples = static_cast<size_t>(avail) * kChannels;
            for (size_t i = 0; i < totalSamples; ++i) {
                out[i] *= gain;
            }
        }

        hr = renderClient->ReleaseBuffer(avail, 0);
        if (hr == AUDCLNT_E_DEVICE_INVALIDATED || FAILED(hr)) {
            deviceLost_.store(true, std::memory_order_release);
            ringNotFullCv_.notify_all();
            break;
        }

        submittedFrames_.fetch_add(static_cast<int64_t>(avail), std::memory_order_release);
    }

    audioClient->Stop();
    ringNotFullCv_.notify_all();
    cleanupMmcss();
}

}
