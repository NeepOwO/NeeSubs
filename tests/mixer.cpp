#include "../src/mixer.hpp"
#include <cassert>

int main()
{
	StereoQueue a(3), b(3);
	float left[] = {0.25f, 0.5f, -0.5f, 0.75f};
	float right[] = {0.5f, -0.25f, 0.f, 1.f};
	a.Push(left, right, 2, 1.f);
	b.Push(left, left, 1, 0.5f);
	float dst[6]{};
	a.Add(dst, 3);
	b.Add(dst, 3);
	assert(dst[0] == 0.375f && dst[1] == 0.625f);
	assert(dst[2] == 0.5f && dst[3] == -0.25f);
	assert(dst[4] == 0.f && dst[5] == 0.f);
	a.Push(left, right, 4, 1.f);
	b.Push(left, right, 3, 0.f);
	float overflow[6]{};
	a.Add(overflow, 3);
	b.Add(overflow, 3);
	for (int i = 0; i < 3; ++i) {
		assert(overflow[2*i] == left[i+1]);
		assert(overflow[2*i+1] == right[i+1]);
	}
}
