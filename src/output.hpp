#pragma once
#include <memory>
class SourceRouter;
class Output {
	struct Device;
	std::unique_ptr<Device> device;
public:
	Output();
	~Output();
	bool Start(SourceRouter &router, unsigned rate);
	void Stop();
	bool Running() const;
};
