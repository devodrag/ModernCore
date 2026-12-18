// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "core/job_system.cpp"
#include <cstdio>

namespace mc {
static int starts;
void LogInfo(const char *, ...) { ++starts; }
} // namespace mc

static void Visit(uint32_t begin, uint32_t end, void *ctx)
{
	auto *hits = static_cast<LONG *>(ctx);
	for (uint32_t i = begin; i < end; ++i) InterlockedIncrement(hits + i);
}

int main()
{
	auto &pool = mc::JobSystem::Instance();
	uint32_t workers = 0;
	for (int cycle = 1; cycle <= 4; ++cycle) {
		pool.InitLazy();
		pool.InitLazy();
		if (cycle == 1) workers = pool.WorkerCount();
		if (mc::starts != cycle || pool.WorkerCount() != workers) {
			puts("FAIL pool did not restart exactly once after device recreation");
			pool.Shutdown();
			return 1;
		}
		LONG hits[257]{};
		for (int wave = 0; wave < 40; ++wave) pool.ParallelFor(257, 17, Visit, hits);
		pool.Shutdown();
		pool.Shutdown();
		pool.ParallelFor(257, 17, Visit, hits);
		if (pool.WorkerCount() || mc::starts != cycle) return 2;
		for (LONG hit : hits) if (hit != 41) return 3;
	}
	std::printf("Job system restarted with %u workers, all ranges visited once\n", workers);
	return 0;
}
