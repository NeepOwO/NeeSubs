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

#include "mixer.hpp"
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class SourceRouter {
public:
	struct SourceItem {
		std::string id;
		std::string name;
	};

	~SourceRouter();
	static std::vector<SourceItem> Enumerate();
	bool Start(const std::vector<std::string> &ids, unsigned rate);
	void Stop();
	void Mix(float *out, size_t frames);

private:
	struct Input {
		obs_source_t *source = nullptr;
		StereoQueue queue;
		explicit Input(unsigned rate) : queue(rate / 8) {}
	};
	std::vector<std::unique_ptr<Input>> inputs;
	static void Capture(void *, obs_source_t *, const audio_data *, bool);
	static void Program(void *, size_t, audio_data *);
};
