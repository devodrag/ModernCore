// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/d3d11_resources.h"
#include <cstdio>

namespace mc::gfx {
static bool failAlloc = false;
static unsigned calls = 0, live = 0;

uint8_t *RawByteBufAlloc(size_t n) noexcept
{
	++calls;
	if (failAlloc) return nullptr;
	auto *p = new (std::nothrow) uint8_t[n];
	if (p) { ++live; memset(p, 0xCD, n); }
	return p;
}

void RawByteBufRecycle(uint8_t *p, size_t) noexcept
{
	if (p) --live;
	delete[] p;
}
} // namespace mc::gfx

int main()
{
	using namespace mc::gfx;
	int failures = 0;
	const auto check = [&](bool ok, const char *label) {
		if (!ok) { ++failures; std::printf("FAIL %s\n", label); }
	};
	constexpr uint8_t pixels[] = { 21, 78, 91, 255, 82, 33, 56, 128 };
	constexpr uint8_t blank[sizeof(pixels)]{};
	{
		RawByteBuf buf;
		check(!buf.ensureWritable(), "empty storage has no writable pixels");
		if (!buf.allocate(sizeof(pixels), false) || buf.empty()) return 1;
		memcpy(buf.data(), pixels, sizeof(pixels));
		auto *queued = buf.retainShare();
		failAlloc = true;
		check(!buf.ensureWritable(), "write lock reports a failed detach");
		check(!buf.allocate(sizeof(pixels), true), "zero initialization reports a failed detach");
		check(buf.isShared() && queued->refs.load() == 2u, "failed copy retains both owners");
		check(memcmp(queued->ptr, pixels, sizeof(pixels)) == 0, "queued BGRA upload survives OOM");
		check(memcmp(buf.data(), pixels, sizeof(pixels)) == 0, "old surface survives OOM");
		failAlloc = false;
		check(buf.allocate(sizeof(pixels), true), "retry succeeds");
		check(!buf.isShared() && buf.data() != queued->ptr, "retry detaches");
		check(memcmp(buf.data(), blank, sizeof(blank)) == 0, "private destination zeroed");
		check(memcmp(queued->ptr, pixels, sizeof(pixels)) == 0, "retry never changes the pending upload");
		queued->Release();
		const unsigned before = calls;
		check(buf.allocate(sizeof(pixels), true), "private clear");
		check(calls == before, "private buffer needs no allocation");
		memcpy(buf.data(), pixels, sizeof(pixels));
		queued = buf.retainShare();
		if (!buf.ensureWritable()) return 1;
		buf.data()[0] = 0;
		check(buf.data()[3] == 255 && buf.data()[7] == 128, "RGB updates retain old alpha");
		check(memcmp(queued->ptr, pixels, sizeof(pixels)) == 0, "private write does not change queued texture");
		queued->Release();
		queued = buf.retainShare();
		failAlloc = true;
		check(!buf.ensureWritable(false), "discard must also fail safely under pressure");
		check(!buf.ensureWritable(), "failed retry does not consume the queued upload");
		queued->Release();
		check(buf.ensureWritable(), "once consumed, no copy is needed under pressure");
		failAlloc = false;
		queued = buf.retainShare();
		check(buf.ensureWritable(false), "discard detaches");
		check(buf.data()[0] == 0xCD && queued->ptr[0] == 0, "discard skips the old bytes");
		queued->Release();
	}
	check(live == 0, "all buffers recycled");
	std::printf("Shared texture buffer: %d failures\n", failures);
	return failures != 0;
}
