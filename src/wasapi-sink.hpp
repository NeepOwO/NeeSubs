/*
OBS Virtual Mic
Copyright (C) 2026 OBS Virtual Mic contributors

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <obs.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class WasapiSink {
public:
	struct DeviceInfo {
		std::string id;
		std::string name;
		bool preferred = false;
	};

	WasapiSink();
	~WasapiSink();

	WasapiSink(const WasapiSink &) = delete;
	WasapiSink &operator=(const WasapiSink &) = delete;

	static std::vector<DeviceInfo> EnumerateRenderDevices();
	static std::string FindPreferredDeviceId();

	bool Start(const std::string &device_id);
	void Stop();
	bool IsRunning() const;
	std::string LastError() const;
	std::string ActiveDeviceName() const;

	void PushAudio(const struct audio_data *audio, bool muted);

private:
	struct Impl;
	std::unique_ptr<Impl> impl;
};
