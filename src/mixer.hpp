#pragma once
#include <algorithm>
#include <cstddef>
#include <mutex>
#include <vector>

// One bounded stereo FIFO per input. The playback clock consumes all inputs together.
class StereoQueue {
	std::mutex mutex;
	std::vector<float> samples;
	size_t head = 0, count = 0;

public:
	explicit StereoQueue(size_t capacity) : samples(capacity * 2) {}

	void Push(const float *left, const float *right, size_t frames, float gain)
	{
		std::lock_guard<std::mutex> guard(mutex);
		for (size_t i = 0; i < frames; ++i) {
			const auto pos = (head + count) % samples.size();
			samples[pos] = gain * left[i];
			samples[pos + 1] = gain * right[i];
			if (count == samples.size())
				head = (head + 2) % samples.size();
			else
				count += 2;
		}
	}

	void Add(float *dst, size_t frames)
	{
		std::lock_guard<std::mutex> guard(mutex);
		const auto n = std::min(frames * 2, count);
		for (size_t i = 0; i < n; ++i)
			dst[i] += samples[(head + i) % samples.size()];
		head = (head + n) % samples.size();
		count -= n;
	}
};
