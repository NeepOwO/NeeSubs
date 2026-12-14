#include "output.hpp"
#include "source-router.hpp"
#include <cstring>

#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_ENGINE
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_GENERATION
#define MA_ENABLE_ONLY_SPECIFIC_BACKENDS
#ifdef _WIN32
#define MA_ENABLE_WASAPI
#elif defined(__APPLE__)
#define MA_ENABLE_COREAUDIO
#else
#define MA_ENABLE_PULSEAUDIO
#endif
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

struct Output::Device {
	ma_context context{};
	ma_device playback{};
	bool initialized = false;
	bool opened = false;
	~Device()
	{
		if (opened)
			ma_device_uninit(&playback);
		if (initialized)
			ma_context_uninit(&context);
	}
};

Output::Output() = default;
Output::~Output() = default;

bool Output::Start(SourceRouter &router, unsigned rate)
{
	auto candidate = std::make_unique<Device>();
	auto *ctx = &candidate->context;
	if (ma_context_init(nullptr, 0, nullptr, ctx) != MA_SUCCESS)
		return false;
	candidate->initialized = true;
	ma_device_info *list = nullptr;
	ma_uint32 count = 0;
	if (ma_context_get_devices(ctx, &list, &count, nullptr, nullptr) != MA_SUCCESS)
		return false;
	for (ma_uint32 i = 0; i < count; ++i) {
#ifdef _WIN32
		// Pack 46 also exposes a separate 16-channel endpoint. Never use it or the default device.
		if (std::strcmp(list[i].name, "CABLE Input (VB-Audio Virtual Cable)") != 0 &&
		    std::strcmp(list[i].name, "OBS Virtual Cable Input") != 0 &&
		    !std::strstr(list[i].name, "(OBS Virtual Microphone)"))
			continue;
#elif defined(__APPLE__)
		if (std::strcmp(list[i].name, "OBS Virtual Mic") != 0)
			continue;
#else
		if (std::strcmp(list[i].id.pulse, "obs_virtual_mic_input") != 0)
			continue;
#endif
		auto cfg = ma_device_config_init(ma_device_type_playback);
		cfg.playback.pDeviceID = &list[i].id;
		cfg.playback.channels = 2;
		cfg.playback.format = ma_format_f32;
		cfg.sampleRate = rate;
		cfg.pUserData = &router;
		cfg.dataCallback = [](ma_device *d, void *out, const void *, ma_uint32 frames) {
			static_cast<SourceRouter *>(d->pUserData)->Mix(static_cast<float *>(out), frames);
		};
		if (ma_device_init(ctx, &cfg, &candidate->playback) != MA_SUCCESS)
			return false;
		candidate->opened = true;
		if (ma_device_start(&candidate->playback) != MA_SUCCESS)
			return false;
		device = std::move(candidate);
		return true;
	}
	return false;
}

void Output::Stop()
{
	device.reset();
}

bool Output::Running() const
{
	return device && ma_device_is_started(&device->playback);
}
