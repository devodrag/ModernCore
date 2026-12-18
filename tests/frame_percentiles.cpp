// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/frame_percentiles.h"
#include <cstdio>

int main()
{
	static mc::gfx::FramePercentiles samples;
	float one{}, tenth{};
	for (unsigned i = 0; i < 999; ++i) samples.Record(1.0f, true);
	samples.Read(one, tenth);
	if (one != 1000.0f || tenth != 0.0f) return 1;
	samples.Record(100.0f, true);
	samples.Read(one, tenth);
	if (tenth != 1000.0f) return 2;
	samples.Record(10.0f, true);
	samples.Read(one, tenth);
	if (one != 1000.0f || tenth != 100.0f) return 3;
	for (unsigned i = 0; i < 5000; ++i) samples.Record(2.0f, true);
	samples.Read(one, tenth);
	if (one != 500.0f || tenth != 500.0f) return 4;
	samples.Record(500.0f, true);
	samples.Read(one, tenth);
	if (one || tenth) return 5;
	for (unsigned i = 0; i < 1000; ++i) samples.Record(1.0f, true);
	samples.Record(1.0f, false);
	samples.Read(one, tenth);
	if (one || tenth) return 6;
	puts("Frame percentiles PASS");
	return 0;
}
