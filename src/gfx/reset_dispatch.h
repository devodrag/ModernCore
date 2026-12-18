// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <d3d9.h>
#include <stdint.h>

namespace mc::gfx {

// [SimThread] A Reset or Present hook can fault either side of its call into the proxy.
struct DeviceDispatch {
	uint32_t sequence = 0;
	HRESULT result = D3DERR_DEVICELOST;

	void Begin()
	{
		++sequence;
		result = D3DERR_DEVICELOST;
	}

	HRESULT RunLocked(CRITICAL_SECTION *lock, auto &&body)
	{
		if (lock) EnterCriticalSection(lock);
		// An SEH fault can unwind to the outer hook boundary without running a C++ destructor.
		__try {
			result = body();
		} __finally {
			if (lock) LeaveCriticalSection(lock);
		}
		return result;
	}

	bool Resolve(uint32_t before, bool returned, HRESULT &hr) const
	{
		if (returned) return true;
		if (sequence == before) return false;
		hr = result;
		return true;
	}
};

using ResetDispatch = DeviceDispatch;

} // namespace mc::gfx
