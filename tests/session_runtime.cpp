// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma comment(lib, "build/obj/moderncore_test.lib")
#pragma comment(lib, "delayimp.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "kernel32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "d3dcompiler.lib")
#include "core/samp_detect.cpp"
#include "core/debug_session.h"
#include "core/debug_diag.h"
#include "core/issue_reporter.h"
#include "ui/overlay_controller.h"
#include <cstdio>
#include <fstream>


static int failures;
static void Check(bool ok, const char *why)
{
	if (!ok) { ++failures; std::printf("FAIL %s\n", why); }
}
static HANDLE completed;
static bool leaked;
static bool summaryOnly;
static int calls;
static volatile bool failOnce;
static void __cdecl Command(const char *) {}
static void __fastcall MockAdd(void *, void *, const char *, void(__cdecl *)(const char *))
{
	++calls;
	if (failOnce) {
		failOnce = false;
		RaiseException(0xE0000081, 0, 0, nullptr);
	}
}

namespace mc {
void IssueReportRecordGpuInfo(ID3D11Device *) {}
void IssueReportRecordFrameTiming(const HitchFrameSample &, bool) {}
void IssueReportNotifyDeviceReset() {}
void IssueReportSubmitAsync(const char *) {}
void IssueReportPollChatStatus() {}
void IssueReportNotifyCrashImmediate(const char *) {}
void IssueReportUploadPendingCrashAsync() {}
void IssueReportNotifyBootOrDegradeAsync(const char *, const char *) {}
void IssueReportSubmitWithDumpAsync(const char *, const char *path, bool silent)
{
	summaryOnly = silent && path == nullptr;
	if (!path) { SetEvent(completed); return; }
	std::ifstream f(path, std::ios::binary);
	std::string report((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	f.close();
	leaked = report.find("PREVIOUS_SESSION_MARKER") != std::string::npos;
	if (silent) DeleteFileA(path);
	SetEvent(completed);
}
}

int main()
{
	using namespace mc;
	Check(!ui::HandleOverlayWndProc(nullptr, WM_KEYDOWN, VK_F9, 0), "closed menu F9 down");
	Check(!ui::HandleOverlayWndProc(nullptr, WM_KEYUP, VK_F9, 0), "closed menu F9 up");
	int first{}, second{};
	void *input = &first;
	g_samp.pInputPtr = &input;
	g_samp.fnInputAddCmd = reinterpret_cast<uintptr_t>(&MockAdd);
	if (!RegisterSampCommand("mc", &Command)) return 2;
	input = &second;
	failOnce = true;
	EnsureSampCommandsRegistered();
	EnsureSampCommandsRegistered();
	EnsureSampCommandsRegistered();
	Check(calls == 3 && g_regCmds[0].registered && !strcmp(g_regCmds[0].name, "mc"), "retry exactly once after reconnect");
	g_samp = {};
	char root[MAX_PATH]{}, dir[MAX_PATH]{};
	if (!GetTempPathA(MAX_PATH, root) || !GetTempFileNameA(root, "mcp", 0, dir)) return 2;
	if (!DeleteFileA(dir) || !CreateDirectoryA(dir, nullptr) || !SetEnvironmentVariableA("TMP",dir)) return 2;
	char actual[MAX_PATH]{};
	std::string base = std::string(dir) + "\\";
	if (!GetTempPathA(MAX_PATH, actual) || base != actual) return 2;
	auto dump = base + "ModernCore_dump.tmp";
	std::ofstream(dump) << "PREVIOUS_SESSION_MARKER";
	completed = CreateEventA(nullptr, TRUE, FALSE, nullptr);
	g_cfg.telemetry = true;
	PublishConfig();
	DebugSessionStart(3, "auto-3m", true);
	Check(IsDebugSessionActive(), "opted-in session starts");
	g_cfg.telemetry = false;
	PublishConfig();
	DebugSessionPollTick();
	Check(!IsDebugSessionActive(), "turning off telemetry cancels the recording");
	DebugSessionStopNow();
	Check(WaitForSingleObject(completed, 500) == WAIT_TIMEOUT, "cancelled recording never uploaded");
	Check(!leaked && GetFileAttributesA(dump.c_str()) != INVALID_FILE_ATTRIBUTES, "unrelated dump untouched");
	g_cfg.telemetry = true;
	PublishConfig();
	DebugSessionStart(3, "auto-3m", true);
	DebugSessionStopNow();
	Check(WaitForSingleObject(completed, 5000) == WAIT_OBJECT_0 && summaryOnly, "automatic report has no attachments");
	Check(!leaked && GetFileAttributesA(dump.c_str()) != INVALID_FILE_ATTRIBUTES, "successful automatic report ignores foreign dump");
	const uint32_t ticket = RequestFrameDump();
	DebugDumpOnSimFrameStart(1, 42, false, true, false, 800, 600);
	DebugDumpOnSimFrameEnd(1);
	Check(DebugDumpBeginRenderExec(42, false), "matching render command");
	DebugDumpEndRenderExec();
	char own[MAX_PATH]{};
	Check(!TakeFrameDump(ticket + 1, own, sizeof(own)), "session isolation");
	Check(TakeFrameDump(ticket, own, sizeof(own)) && strcmp(own, dump.c_str()), "owned temporary path");
	Check(!TakeFrameDump(ticket, own, sizeof(own)), "single consumer");
	if (*own) DeleteFileA(own);
	CloseHandle(completed);
	DeleteFileA(dump.c_str());
	DeleteFileA((base + "ModernCore_autodebug.tmp").c_str());
	RemoveDirectoryA(dir);
	return failures != 0;
}
