/*
OBS Virtual Mic
Copyright (C) 2026 OBS Virtual Mic contributors

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "wasapi-sink.hpp"
#include "constants.hpp"
#include "plugin-support.h"

#include <obs.h>
#include <media-io/audio-resampler.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <mmreg.h>
#include <avrt.h>

namespace {

constexpr DWORD kBufferDurationHns = 10000000;
constexpr size_t kRingFrames = 48000;
const GUID kIeeeFloat = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

template<typename T> class ComPtr {
	T *p = nullptr;

public:
	ComPtr() = default;
	~ComPtr() { reset(); }
	ComPtr(const ComPtr &) = delete;
	ComPtr &operator=(const ComPtr &) = delete;
	T **out()
	{
		reset();
		return &p;
	}
	T *get() const { return p; }
	T *operator->() const { return p; }
	explicit operator bool() const { return p != nullptr; }
	void reset()
	{
		if (p) {
			p->Release();
			p = nullptr;
		}
	}
};

std::string WideToUtf8(const wchar_t *text)
{
	if (!text || !text[0])
		return {};
	const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
	if (size <= 1)
		return {};
	std::string out(static_cast<size_t>(size - 1), '\0');
	WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
	return out;
}

std::wstring Utf8ToWide(const std::string &text)
{
	if (text.empty())
		return {};
	const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
	if (size <= 1)
		return {};
	std::wstring out(static_cast<size_t>(size - 1), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), size);
	return out;
}

bool DeviceNameIsPreferred(const std::string &name)
{
	return name.find(vmic::kPreferredRenderName) != std::string::npos;
}

bool IsIeeeFloat(const WAVEFORMATEX *wfex)
{
	if (!wfex)
		return false;
	if (wfex->wFormatTag == WAVE_FORMAT_IEEE_FLOAT)
		return true;
	if (wfex->wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
		const auto *ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE *>(wfex);
		return ext->SubFormat == kIeeeFloat;
	}
	return false;
}

enum speaker_layout ChannelCountToSpeakers(WORD channels)
{
	switch (channels) {
	case 1:
		return SPEAKERS_MONO;
	case 2:
		return SPEAKERS_STEREO;
	case 3:
		return SPEAKERS_2POINT1;
	case 4:
		return SPEAKERS_4POINT0;
	case 5:
		return SPEAKERS_4POINT1;
	case 6:
		return SPEAKERS_5POINT1;
	case 8:
		return SPEAKERS_7POINT1;
	default:
		return SPEAKERS_STEREO;
	}
}

enum audio_format MixAudioFormat(const WAVEFORMATEX *wfex)
{
	if (IsIeeeFloat(wfex))
		return AUDIO_FORMAT_FLOAT;
	if (wfex->wBitsPerSample == 16)
		return AUDIO_FORMAT_16BIT;
	if (wfex->wBitsPerSample == 32)
		return AUDIO_FORMAT_32BIT;
	return AUDIO_FORMAT_FLOAT;
}

class FrameRing {
public:
	void Reset(size_t new_frame_size, size_t capacity_frames)
	{
		std::lock_guard<std::mutex> lock(mutex);
		frame_size = new_frame_size;
		capacity = capacity_frames;
		buffer.assign(frame_size * capacity_frames, 0);
		read_pos = write_pos = count = 0;
	}

	void Write(const uint8_t *src, size_t frames)
	{
		if (!src || frames == 0 || capacity == 0)
			return;
		std::lock_guard<std::mutex> lock(mutex);
		if (frames >= capacity) {
			src += (frames - (capacity - 1)) * frame_size;
			frames = capacity - 1;
			read_pos = write_pos = count = 0;
		}
		while (count + frames > capacity) {
			read_pos = (read_pos + 1) % capacity;
			--count;
		}
		for (size_t i = 0; i < frames; i++) {
			memcpy(buffer.data() + write_pos * frame_size, src + i * frame_size, frame_size);
			write_pos = (write_pos + 1) % capacity;
			++count;
		}
	}

	size_t Read(uint8_t *dst, size_t frames)
	{
		if (!dst || frames == 0 || capacity == 0)
			return 0;
		std::lock_guard<std::mutex> lock(mutex);
		const size_t available = std::min(frames, count);
		for (size_t i = 0; i < available; i++) {
			memcpy(dst + i * frame_size, buffer.data() + read_pos * frame_size, frame_size);
			read_pos = (read_pos + 1) % capacity;
			--count;
		}
		if (available < frames)
			memset(dst + available * frame_size, 0, (frames - available) * frame_size);
		return available;
	}

private:
	std::mutex mutex;
	std::vector<uint8_t> buffer;
	size_t frame_size = 0;
	size_t capacity = 0;
	size_t read_pos = 0;
	size_t write_pos = 0;
	size_t count = 0;
};

HRESULT GetDeviceName(IMMDevice *device, std::string &name)
{
	ComPtr<IPropertyStore> props;
	HRESULT hr = device->OpenPropertyStore(STGM_READ, props.out());
	if (FAILED(hr))
		return hr;

	PROPVARIANT var;
	PropVariantInit(&var);
	hr = props->GetValue(PKEY_Device_FriendlyName, &var);
	if (SUCCEEDED(hr) && var.pwszVal)
		name = WideToUtf8(var.pwszVal);
	PropVariantClear(&var);
	return hr;
}

struct ComInit {
	bool uninit = false;
	HRESULT hr = S_OK;

	ComInit()
	{
		hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		uninit = hr == S_OK;
	}

	~ComInit()
	{
		if (uninit)
			CoUninitialize();
	}

	bool ok() const { return hr == S_OK || hr == S_FALSE || hr == RPC_E_CHANGED_MODE; }
};

} // namespace

struct WasapiSink::Impl {
	std::thread thread;
	std::atomic<bool> running{false};
	std::atomic<bool> ready{false};
	std::mutex mutex;
	std::mutex resampler_mutex;
	std::condition_variable cv;
	std::string device_id;
	std::string device_name;
	std::string error;
	FrameRing ring;
	audio_resampler_t *resampler = nullptr;
	resample_info from{};
	resample_info to{};
	UINT32 buffer_frames = 0;
	UINT32 frame_size = 0;
	HANDLE stop_event = nullptr;

	void SetError(const char *msg, HRESULT hr)
	{
		char buf[320];
		snprintf(buf, sizeof(buf), "%s (%08lX)", msg, static_cast<unsigned long>(hr));
		std::lock_guard<std::mutex> lock(mutex);
		error = buf;
		obs_log(LOG_WARNING, "%s", buf);
	}

	void DestroyResampler()
	{
		std::lock_guard<std::mutex> lock(resampler_mutex);
		if (resampler) {
			audio_resampler_destroy(resampler);
			resampler = nullptr;
		}
	}

	void Worker();
};

WasapiSink::WasapiSink() : impl(std::make_unique<Impl>()) {}

WasapiSink::~WasapiSink()
{
	Stop();
}

std::vector<WasapiSink::DeviceInfo> WasapiSink::EnumerateRenderDevices()
{
	std::vector<DeviceInfo> devices;
	ComInit com;
	if (!com.ok())
		return devices;

	ComPtr<IMMDeviceEnumerator> enumerator;
	HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
				      reinterpret_cast<void **>(enumerator.out()));
	if (FAILED(hr))
		return devices;

	ComPtr<IMMDeviceCollection> collection;
	hr = enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, collection.out());
	if (FAILED(hr))
		return devices;

	UINT count = 0;
	collection->GetCount(&count);
	for (UINT i = 0; i < count; i++) {
		ComPtr<IMMDevice> device;
		if (FAILED(collection->Item(i, device.out())) || !device)
			continue;

		LPWSTR wid = nullptr;
		if (FAILED(device->GetId(&wid)) || !wid)
			continue;

		DeviceInfo info;
		info.id = WideToUtf8(wid);
		CoTaskMemFree(wid);
		GetDeviceName(device.get(), info.name);
		info.preferred = DeviceNameIsPreferred(info.name);
		devices.push_back(std::move(info));
	}

	std::stable_sort(devices.begin(), devices.end(), [](const DeviceInfo &a, const DeviceInfo &b) {
		if (a.preferred != b.preferred)
			return a.preferred;
		return a.name < b.name;
	});
	return devices;
}

std::string WasapiSink::FindPreferredDeviceId()
{
	for (const auto &device : EnumerateRenderDevices()) {
		if (device.preferred)
			return device.id;
	}
	return {};
}

void WasapiSink::Impl::Worker()
{
	ComInit com;
	if (!com.ok()) {
		SetError("Failed to initialize COM", com.hr);
		cv.notify_all();
		return;
	}

	ComPtr<IMMDeviceEnumerator> enumerator;
	HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
				      reinterpret_cast<void **>(enumerator.out()));
	if (FAILED(hr)) {
		SetError("Failed to create device enumerator", hr);
		cv.notify_all();
		return;
	}

	std::string id = device_id;
	if (id.empty() || id == vmic::kAutoDeviceId) {
		for (const auto &info : WasapiSink::EnumerateRenderDevices()) {
			if (info.preferred) {
				id = info.id;
				break;
			}
		}
	}

	if (id.empty()) {
		SetError("OBS Virtual Cable Input was not found. Install the driver or pick another playback device.",
			 E_FAIL);
		cv.notify_all();
		return;
	}

	ComPtr<IMMDevice> device;
	const std::wstring wid = Utf8ToWide(id);
	hr = enumerator->GetDevice(wid.c_str(), device.out());
	if (FAILED(hr) || !device) {
		SetError("Failed to open playback device", hr);
		cv.notify_all();
		return;
	}

	GetDeviceName(device.get(), device_name);

	ComPtr<IAudioClient> client;
	hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(client.out()));
	if (FAILED(hr)) {
		SetError("Failed to activate IAudioClient", hr);
		cv.notify_all();
		return;
	}

	WAVEFORMATEX *wfex = nullptr;
	hr = client->GetMixFormat(&wfex);
	if (FAILED(hr) || !wfex) {
		SetError("Failed to get mix format", hr);
		cv.notify_all();
		return;
	}

	bool event_driven = true;
	hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED,
				AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_NOPERSIST, kBufferDurationHns, 0,
				wfex, nullptr);
	if (FAILED(hr)) {
		event_driven = false;
		client.reset();
		hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(client.out()));
		if (SUCCEEDED(hr)) {
			hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_NOPERSIST,
						kBufferDurationHns, 0, wfex, nullptr);
		}
	}
	if (FAILED(hr)) {
		CoTaskMemFree(wfex);
		SetError("Failed to initialize WASAPI client", hr);
		cv.notify_all();
		return;
	}

	HANDLE event = nullptr;
	if (event_driven) {
		event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
		if (event)
			client->SetEventHandle(event);
	}

	hr = client->GetBufferSize(&buffer_frames);
	if (FAILED(hr)) {
		if (event)
			CloseHandle(event);
		CoTaskMemFree(wfex);
		SetError("Failed to get WASAPI buffer size", hr);
		cv.notify_all();
		return;
	}

	ComPtr<IAudioRenderClient> render;
	hr = client->GetService(__uuidof(IAudioRenderClient), reinterpret_cast<void **>(render.out()));
	if (FAILED(hr)) {
		if (event)
			CloseHandle(event);
		CoTaskMemFree(wfex);
		SetError("Failed to get IAudioRenderClient", hr);
		cv.notify_all();
		return;
	}

	frame_size = wfex->nBlockAlign;
	to.samples_per_sec = wfex->nSamplesPerSec;
	to.speakers = ChannelCountToSpeakers(wfex->nChannels);
	to.format = MixAudioFormat(wfex);

	audio_t *obs_audio = obs_get_audio();
	const struct audio_output_info *info = obs_audio ? audio_output_get_info(obs_audio) : nullptr;
	if (!info) {
		if (event)
			CloseHandle(event);
		CoTaskMemFree(wfex);
		SetError("OBS audio output is not ready", E_FAIL);
		cv.notify_all();
		return;
	}

	from.samples_per_sec = info->samples_per_sec;
	from.speakers = info->speakers;
	from.format = AUDIO_FORMAT_FLOAT_PLANAR;

	{
		std::lock_guard<std::mutex> lock(resampler_mutex);
		resampler = audio_resampler_create(&to, &from);
	}
	if (!resampler) {
		if (event)
			CloseHandle(event);
		CoTaskMemFree(wfex);
		SetError("Failed to create audio resampler", E_FAIL);
		cv.notify_all();
		return;
	}

	ring.Reset(frame_size, kRingFrames);
	stop_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if (!stop_event) {
		if (event)
			CloseHandle(event);
		CoTaskMemFree(wfex);
		DestroyResampler();
		SetError("Failed to create stop event", HRESULT_FROM_WIN32(GetLastError()));
		cv.notify_all();
		return;
	}

	hr = client->Start();
	if (FAILED(hr)) {
		if (event)
			CloseHandle(event);
		if (stop_event) {
			CloseHandle(stop_event);
			stop_event = nullptr;
		}
		CoTaskMemFree(wfex);
		DestroyResampler();
		SetError("Failed to start WASAPI client", hr);
		cv.notify_all();
		return;
	}

	DWORD mmcss_task = 0;
	HANDLE mmcss = AvSetMmThreadCharacteristicsW(L"Audio", &mmcss_task);
	ready = true;
	cv.notify_all();
	obs_log(LOG_INFO, "WASAPI sink started on '%s'", device_name.c_str());

	while (running) {
		if (event) {
			HANDLE waits[2] = {event, stop_event};
			const DWORD wait = WaitForMultipleObjects(2, waits, FALSE, 100);
			if (wait == WAIT_OBJECT_0 + 1)
				break;
		} else if (WaitForSingleObject(stop_event, 10) == WAIT_OBJECT_0) {
			break;
		}

		UINT32 padding = 0;
		hr = client->GetCurrentPadding(&padding);
		if (FAILED(hr))
			break;

		const UINT32 available = buffer_frames > padding ? buffer_frames - padding : 0;
		if (available == 0)
			continue;

		BYTE *data = nullptr;
		hr = render->GetBuffer(available, &data);
		if (FAILED(hr) || !data)
			break;

		const size_t got = ring.Read(data, available);
		render->ReleaseBuffer(available, got == 0 ? AUDCLNT_BUFFERFLAGS_SILENT : 0);
	}

	client->Stop();
	if (mmcss)
		AvRevertMmThreadCharacteristics(mmcss);
	if (event)
		CloseHandle(event);
	if (stop_event) {
		CloseHandle(stop_event);
		stop_event = nullptr;
	}
	CoTaskMemFree(wfex);
	DestroyResampler();
}

bool WasapiSink::Start(const std::string &device_id)
{
	Stop();

	impl->device_id = device_id;
	{
		std::lock_guard<std::mutex> lock(impl->mutex);
		impl->error.clear();
	}
	impl->ready = false;
	impl->running = true;
	impl->thread = std::thread([this]() { impl->Worker(); });

	std::unique_lock<std::mutex> lock(impl->mutex);
	impl->cv.wait_for(lock, std::chrono::seconds(5), [this]() { return impl->ready.load() || !impl->error.empty(); });
	return impl->ready;
}

void WasapiSink::Stop()
{
	impl->running = false;
	impl->ready = false;
	if (impl->stop_event)
		SetEvent(impl->stop_event);
	if (impl->thread.joinable())
		impl->thread.join();
	impl->DestroyResampler();
	impl->device_name.clear();
}

bool WasapiSink::IsRunning() const
{
	return impl && impl->ready && impl->running;
}

std::string WasapiSink::LastError() const
{
	std::lock_guard<std::mutex> lock(impl->mutex);
	return impl->error;
}

std::string WasapiSink::ActiveDeviceName() const
{
	return impl->device_name;
}

void WasapiSink::PushAudio(const struct audio_data *audio, bool muted)
{
	if (!impl->ready || !audio || audio->frames == 0)
		return;

	std::lock_guard<std::mutex> lock(impl->resampler_mutex);
	if (!impl->resampler)
		return;

	uint8_t *output[MAX_AV_PLANES] = {};
	uint32_t out_frames = 0;
	uint64_t ts_offset = 0;
	const uint8_t *input[MAX_AV_PLANES] = {};
	for (size_t i = 0; i < MAX_AV_PLANES; i++)
		input[i] = audio->data[i];

	if (!audio_resampler_resample(impl->resampler, output, &out_frames, &ts_offset, input, audio->frames))
		return;

	if (muted && output[0] && out_frames)
		memset(output[0], 0, static_cast<size_t>(out_frames) * impl->frame_size);

	if (output[0] && out_frames)
		impl->ring.Write(output[0], out_frames);
}

#else

struct WasapiSink::Impl {
	std::string error = "Windows only";
};

WasapiSink::WasapiSink() : impl(std::make_unique<Impl>()) {}
WasapiSink::~WasapiSink() = default;

std::vector<WasapiSink::DeviceInfo> WasapiSink::EnumerateRenderDevices()
{
	return {};
}

std::string WasapiSink::FindPreferredDeviceId()
{
	return {};
}

bool WasapiSink::Start(const std::string &)
{
	impl->error = "OBS Virtual Mic currently supports Windows only.";
	return false;
}

void WasapiSink::Stop() {}

bool WasapiSink::IsRunning() const
{
	return false;
}

std::string WasapiSink::LastError() const
{
	return impl->error;
}

std::string WasapiSink::ActiveDeviceName() const
{
	return {};
}

void WasapiSink::PushAudio(const struct audio_data *, bool) {}

#endif
