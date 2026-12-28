#include "waveout_driver.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include "../pulse.h"
#endif

namespace deep303 {

namespace {

constexpr float kPositiveScale = 32767.0f;
constexpr float kNegativeScale = 32768.0f;
constexpr std::int32_t kInt16Min = -32768;
constexpr std::int32_t kInt16Max = 32767;

}  // namespace

void WaveOutDriver::convertToInt16(const float* src, std::int16_t* dst, std::size_t count) noexcept {
    for (std::size_t i = 0; i < count; ++i) {
        float v = src[i];
        if (std::isnan(v)) {
            v = 0.0f;
        }
        v = std::clamp(v, -1.0f, 1.0f);
        const float scaled = (v < 0.0f) ? (v * kNegativeScale) : (v * kPositiveScale);
        const std::int32_t rounded = (scaled < 0.0f)
            ? static_cast<std::int32_t>(scaled - 0.5f)
            : static_cast<std::int32_t>(scaled + 0.5f);
        dst[i] = static_cast<std::int16_t>(std::clamp(rounded, kInt16Min, kInt16Max));
    }
}

WaveOutDriver::~WaveOutDriver() {
    close();
}

bool WaveOutDriver::isOpen() const noexcept {
    return open_;
}

bool WaveOutDriver::isRunning() const noexcept {
    return running_.load(std::memory_order_acquire);
}

std::size_t WaveOutDriver::latencyFrames() const noexcept {
    return kFramesPerBuffer * kBufferCount;
}

const char* WaveOutDriver::lastError() const noexcept {
    return error_;
}

#ifdef _WIN32

namespace {

constexpr std::size_t kStopPollLimit = 2000;
constexpr DWORD kStopPollMs = 1;

}  // namespace

namespace {
template<typename T>struct Com {
    T* p=nullptr;
    ~Com(){if(p)p->Release();}
    T* operator->(){return p;}
};
struct AutoHandle{
    HANDLE value=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    ~AutoHandle(){if(value)CloseHandle(value);}
};
}
DWORD WINAPI WaveOutDriver::threadEntry(void* arg){
    auto& d=*static_cast<WaveOutDriver*>(arg);
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(SUCCEEDED(hr)){
        d.stream();
        CoUninitialize();
    }
    SetEvent(d.ready_);
    d.running_=false;
    return 0;
}
void WaveOutDriver::stream(){
    Com<IMMDeviceEnumerator> en; Com<IMMDevice> device;
    AutoHandle event;Com<IAudioClient> client;Com<IAudioRenderClient> output;
    if(!event.value)return;
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,
       __uuidof(IMMDeviceEnumerator),reinterpret_cast<void**>(&en.p))))return;
    if(FAILED(en->GetDefaultAudioEndpoint(eRender,eConsole,&device.p)))return;
    if(FAILED(device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(&client.p))))return;
    WAVEFORMATEX fmt{};
    fmt.wFormatTag=WAVE_FORMAT_IEEE_FLOAT;fmt.nChannels=2;fmt.nSamplesPerSec=44100;
    fmt.nBlockAlign=8;fmt.nAvgBytesPerSec=44100*8;fmt.wBitsPerSample=32;
    DWORD flags=AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    if(FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,flags,300000,0,&fmt,nullptr)))return;
    UINT32 size=0;
    if(FAILED(client->GetBufferSize(&size))||!size||size>44100)return;
    if(FAILED(client->SetEventHandle(event.value)))return;
    if(FAILED(client->GetService(__uuidof(IAudioRenderClient),reinterpret_cast<void**>(&output.p))))return;
    BYTE* data=nullptr;
    if(FAILED(output->GetBuffer(size,&data)))return;
    if(FAILED(output->ReleaseBuffer(size,AUDCLNT_BUFFERFLAGS_SILENT)))return;
    StreamMeter meter{};meter.total=size;
    if(FAILED(client->Start()))return;
    wasapi_=true;running_=true;SetEvent(ready_);
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_HIGHEST);
    HANDLE waits[]={quit_,event.value};
    while(WaitForMultipleObjects(2,waits,FALSE,2000)==WAIT_OBJECT_0+1){
        UINT32 pending=0;
        if(FAILED(client->GetCurrentPadding(&pending)))break;
        auto job=refill(size,pending);
        if(!job.frames)continue;
        if(FAILED(output->GetBuffer(job.frames,&data)))break;
        queued_=job.queued;
        auto rate=meter.update(job.frames,pending,pulse::now());
        if(rate)measured_=rate;
        auto f=reinterpret_cast<float*>(data);
        render_(context_,f,job.frames);
        for(unsigned i=0;i<2*job.frames;i++)f[i]=std::isfinite(f[i])?std::clamp(f[i],-1.f,1.f):0.f;
        if(FAILED(output->ReleaseBuffer(job.frames,0)))break;
    }
    client->Stop();
}
void WaveOutDriver::joinWorker(){
    if(worker_){SetEvent(quit_);WaitForSingleObject(worker_,INFINITE);CloseHandle(worker_);worker_=nullptr;}
    if(ready_){CloseHandle(ready_);ready_=nullptr;}
    if(quit_){CloseHandle(quit_);quit_=nullptr;}
}

bool WaveOutDriver::open(WaveOutRenderFn render, void* context) noexcept {
    if(!render)return false;
    render_=render;context_=context;open_=true;return true;
}
bool WaveOutDriver::openFallback(WaveOutRenderFn render, void* context) noexcept {
    if (open_) {
        return true;
    }
    if (render == nullptr) {
        error_ = "render callback is null";
        return false;
    }

    render_ = render;
    context_ = context;

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = kChannels;
    format.nSamplesPerSec = kSampleRate;
    format.wBitsPerSample = kBitsPerSample;
    format.nBlockAlign = static_cast<WORD>(kChannels * kBitsPerSample / 8u);
    format.nAvgBytesPerSec = static_cast<DWORD>(kSampleRate) * static_cast<DWORD>(format.nBlockAlign);
    format.cbSize = 0;

    const MMRESULT openResult = waveOutOpen(
        &device_,
        WAVE_MAPPER,
        &format,
        reinterpret_cast<DWORD_PTR>(&WaveOutDriver::waveOutProc),
        reinterpret_cast<DWORD_PTR>(this),
        CALLBACK_FUNCTION);
    if (openResult != MMSYSERR_NOERROR) {
        device_ = nullptr;
        error_ = "waveOutOpen failed - no usable audio output device";
        render_ = nullptr;
        context_ = nullptr;
        return false;
    }

    preparedCount_ = 0;
    for (std::size_t i = 0; i < kBufferCount; ++i) {
        WAVEHDR& header = headers_[i];
        header = WAVEHDR{};
        header.lpData = reinterpret_cast<LPSTR>(&pcm_[i * kSamplesPerBuffer]);
        header.dwBufferLength = static_cast<DWORD>(kSamplesPerBuffer * sizeof(std::int16_t));
        header.dwUser = static_cast<DWORD_PTR>(i);
        const MMRESULT prepResult = waveOutPrepareHeader(device_, &header, sizeof(WAVEHDR));
        if (prepResult != MMSYSERR_NOERROR) {
            releaseHeaders();
            waveOutClose(device_);
            device_ = nullptr;
            render_ = nullptr;
            context_ = nullptr;
            error_ = "waveOutPrepareHeader failed";
            return false;
        }
        ++preparedCount_;
    }

    open_ = true;
    error_ = "";
    return true;
}

bool WaveOutDriver::start() noexcept {
    if(!open_)return false;
    if(running_)return true;
    if(!device_){
        joinWorker();wasapi_=false;measured_=0;
        quit_=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        ready_=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(quit_&&ready_)worker_=CreateThread(nullptr,0,threadEntry,this,0,nullptr);
        if(worker_&&WaitForSingleObject(ready_,5000)==WAIT_OBJECT_0&&wasapi_)return true;
        joinWorker();wasapi_=false;
        open_=false;
        if(!openFallback(render_,context_))return false;
    }
    fallbackMeter_={};queued_=.03;
    if (!open_ || device_ == nullptr) {
        error_ = "waveOut device is not open";
        return false;
    }
    if (running_.load(std::memory_order_acquire)) {
        return true;
    }

    running_.store(true, std::memory_order_release);
    for (std::size_t i = 0; i < kBufferCount; ++i) {
        fillSlot(i);
        inFlight_.fetch_add(1, std::memory_order_acq_rel);
        if (waveOutWrite(device_, &headers_[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            inFlight_.fetch_sub(1, std::memory_order_acq_rel);
            running_.store(false, std::memory_order_release);
            drainAndReset();
            error_ = "waveOutWrite failed";
            return false;
        }
    }

    error_ = "";
    return true;
}

void WaveOutDriver::stop() noexcept {
    joinWorker();
    running_.store(false, std::memory_order_release);
    if (device_ != nullptr) {
        drainAndReset();
    }
}

void WaveOutDriver::close() noexcept {
    if (!open_) {
        return;
    }
    stop();
    if (device_ != nullptr) {
        releaseHeaders();
        for (std::size_t attempt = 0; attempt < kStopPollLimit; ++attempt) {
            if (waveOutClose(device_) == MMSYSERR_NOERROR) {
                break;
            }
            Sleep(kStopPollMs);
        }
        device_ = nullptr;
    }
    open_ = false;
    running_.store(false, std::memory_order_release);
    render_ = nullptr;
    context_ = nullptr;
}

void WaveOutDriver::drainAndReset() noexcept {
    for (std::size_t attempt = 0; attempt < kStopPollLimit; ++attempt) {
        if (inFlight_.load(std::memory_order_acquire) == 0) {
            return;
        }
        waveOutReset(device_);
        Sleep(kStopPollMs);
    }
}

void WaveOutDriver::releaseHeaders() noexcept {
    if (device_ != nullptr) {
        for (std::size_t i = 0; i < preparedCount_; ++i) {
            waveOutUnprepareHeader(device_, &headers_[i], sizeof(WAVEHDR));
        }
    }
    preparedCount_ = 0;
}

void WaveOutDriver::fillSlot(std::size_t slot) noexcept {
    std::lock_guard<std::mutex> lock(renderMutex_);
    float* floats = &floats_[slot * kSamplesPerBuffer];
    std::int16_t* pcm = &pcm_[slot * kSamplesPerBuffer];
    std::fill(floats, floats + kSamplesPerBuffer, 0.0f);
    if (render_ != nullptr) {
        int hz=fallbackMeter_.update(kFramesPerBuffer,3*kFramesPerBuffer,pulse::now());
        if(hz)measured_=hz;
        render_(context_, floats, kFramesPerBuffer);
    }
    convertToInt16(floats, pcm, kSamplesPerBuffer);
}

void WaveOutDriver::onBufferDone(WAVEHDR* header) noexcept {
    const std::size_t slot = static_cast<std::size_t>(header->dwUser);
    if (slot >= kBufferCount) {
        return;
    }
    if (running_.load(std::memory_order_acquire) && device_ != nullptr) {
        fillSlot(slot);
        if (waveOutWrite(device_, header, sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
            return;
        }
        running_.store(false, std::memory_order_release);
    }
    inFlight_.fetch_sub(1, std::memory_order_acq_rel);
}

void CALLBACK WaveOutDriver::waveOutProc(HWAVEOUT, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR) {
    if (uMsg != WOM_DONE) {
        return;
    }
    WaveOutDriver* self = reinterpret_cast<WaveOutDriver*>(dwInstance);
    WAVEHDR* header = reinterpret_cast<WAVEHDR*>(dwParam1);
    if (self == nullptr || header == nullptr) {
        return;
    }
    self->onBufferDone(header);
}

#else

// Non-Windows stub: keeps the translation unit compilable in headless builds.
bool WaveOutDriver::open(WaveOutRenderFn, void*) noexcept {
    error_ = "waveOut driver is only available on Windows";
    return false;
}

bool WaveOutDriver::start() noexcept {
    error_ = "waveOut driver is only available on Windows";
    return false;
}

void WaveOutDriver::stop() noexcept {
    running_.store(false, std::memory_order_release);
}

void WaveOutDriver::close() noexcept {
    running_.store(false, std::memory_order_release);
    open_ = false;
    render_ = nullptr;
    context_ = nullptr;
}

#endif

}  // namespace deep303
