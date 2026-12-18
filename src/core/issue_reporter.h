// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <d3d11.h>
#include <stdint.h>

namespace mc {

struct HitchFrameSample {
	uint64_t frameId  = 0;
	float    dtMs     = 0.0f;
	float    execMs   = 0.0f;
	float    presMs   = 0.0f;
	float    simMs    = 0.0f;
	uint32_t cmdBytes = 0;
	uint32_t dRb      = 0;
	uint32_t dFull    = 0;
	uint32_t dNoow    = 0;
	uint32_t dFnt     = 0;
};

// Records DXGI adapter info once at D3D11Presenter::Init for /debug reports.
void IssueReportRecordGpuInfo(ID3D11Device *dev);

// Records per-frame timing into a lock-free ring and triggers a silent auto-hitch report on real spikes.
void IssueReportRecordFrameTiming(const HitchFrameSample &sample, bool focused);

// Suppresses false hitch triggers right after a D3D9/DXGI device reset.
void IssueReportNotifyDeviceReset();

// Starts an async report (arms 1-frame dump, uploads text logs via WinHTTP; never captures screenshots).
void IssueReportSubmitAsync(const char *descriptionAnsi);

// Manual sessions include attachments. Automatic sessions send only the summary.
void IssueReportSubmitWithDumpAsync(const char *descriptionAnsi, const char *customDumpPath, bool silent = false);

// Called on main/Sim thread (UiTick) to flush completed report status message to SA-MP chat safely.
void IssueReportPollChatStatus();

// With consent, send the crash trace and system information on a separate thread.
void IssueReportNotifyCrashImmediate(const char *summary);

// Check for a pending crash report when the main device becomes ready.
void IssueReportUploadPendingCrashAsync();

// Uploads boot failure / L1 passive fallback / runtime degrade logs automatically (1-shot per session).
void IssueReportNotifyBootOrDegradeAsync(const char *tag, const char *reason);

} // namespace mc
