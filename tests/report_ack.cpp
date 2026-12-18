// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
// Exercise the real workers offline. A sampled background response has no stored report ID.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#pragma comment(lib, "user32.lib")

namespace {
std::string_view response;
std::string logText, chat;
DWORD g_testStatus = 200, chunk = 5;
bool readError = false;
char g_pendingPath[MAX_PATH]{};
int errors = 0;

void Check(bool ok, const char *what)
{
	if (!ok) { ++errors; printf("FAIL %s\n", what); }
}

HINTERNET FakeHandle() { return &g_testStatus; }
BOOL FakeStatus(void *, DWORD, const wchar_t *, void *value, DWORD *, DWORD *)
{
	*static_cast<DWORD *>(value) = g_testStatus;
	return TRUE;
}
BOOL FakeAvailable(void *, DWORD *bytes)
{
	*bytes = (std::min)(chunk, static_cast<DWORD>(response.size()));
	return TRUE;
}
BOOL FakeRead(void *, void *out, DWORD size, DWORD *got)
{
	if (readError && response.size() <= chunk) return FALSE;
	*got = (std::min)(static_cast<DWORD>(response.size()), size);
	memcpy(out, response.data(), *got);
	response.remove_prefix(*got);
	return TRUE;
}

template<typename... T> BOOL Success(T...) { return TRUE; }
template<typename... T> HINTERNET Open(T...) { return FakeHandle(); }
}

#define WinHttpOpen Open
#define WinHttpConnect Open
#define WinHttpOpenRequest Open
#define WinHttpSetTimeouts Success
#define WinHttpSendRequest Success
#define WinHttpReceiveResponse Success
#define WinHttpCloseHandle Success
#define WinHttpQueryHeaders FakeStatus
#define WinHttpQueryDataAvailable FakeAvailable
#define WinHttpReadData FakeRead
#include "../src/core/issue_reporter.cpp"

namespace mc {
Config g_cfg{};
bool AutoReportsEnabled() { return g_cfg.enabled && g_cfg.telemetry; }
Config ReadPublishedConfig() { return g_cfg; }
uint32_t GetMaxFps() { return 0; }
const char *LogPath() { return ""; }
const char *IniPath() { return ""; }
const char *PrevLogPath() { return ""; }
const char *PendingCrashPath() { return g_pendingPath; }
void TelemetryRead(TelemetrySnapshot &) {}
DiagCounters &Diag() { static DiagCounters d{}; return d; }
uint32_t RequestFrameDump() { return 0; }
bool TakeFrameDump(uint32_t, char *, size_t) { return false; }
bool IsSimDumpActive() { return false; }
void FlushPendingSampChatOnSimThread() {}
void SendSampChatInfo(const char *s) { chat = s; }
void LogInfo(const char *fmt, ...)
{
	char msg[512]{};
	va_list args;
	va_start(args, fmt);
	vsnprintf(msg, sizeof(msg), fmt, args);
	va_end(args);
	logText = msg;
}
void LogWarn(const char *, ...) {}
}

namespace {
void Run(std::string_view reply, int expected, bool silent = true)
{
	response = reply;
	logText.clear();
	chat.clear();
	auto *args = new mc::WorkerArgs();
	args->silent = silent;
	args->descUtf8 = silent ? "[AUTO-BG]" : "manual";
	mc::ReportWorkerProc(args);
	mc::IssueReportPollChatStatus();
	const std::string tag = "report #" + std::to_string(expected) + " ";
	const bool accepted = logText.find("uploaded report #") != std::string::npos;
	Check(expected ? accepted && logText.find(tag) != std::string::npos : !accepted, "incorrect upload acknowledgement");
	if (silent) Check(chat.empty(), "background report produced chat");
	else Check(expected ? chat.find(tag) != std::string::npos : chat.find("report #") == std::string::npos && !chat.empty(), "incorrect manual status");
}

void Crash(std::string_view reply)
{
	response = reply;
	auto *args = new mc::CrashUploadArgs{};
	strcpy_s(args->summary, "[AUTO-CRASH] Code=0xC0000005");
	mc::CrashReportWorkerProc(args);
}
}

int main()
{
	mc::g_cfg.telemetry = true;
	constexpr auto skipped = R"({"ok": true, "id": 0, "sampled": false})";
	Run(skipped, 0);
	Check(logText.find("skipped by server") != std::string::npos, "sampling was not explained");
	Run(skipped, 0, false);
	Run(R"({"sampled":true,"id":2147483647,"ok":true})", 2147483647);
	Run(R"({"ok": true, "id": 112768})", 112768, false);
	Run(" { \"id\" : 9 , \"ok\" : true }\n", 9);
	Run("{}", 0, false);
	for (const char *bad : { "", "not JSON", R"({"ok":false,"id":44})", R"({"id":33})", R"({"ok":true,"id":00})", R"({"ok":true,"id":0})",
	                         R"({"ok":true,"id":-1})", R"({"ok":true,"id":2147483648})",
	                         R"({"ok":true,"id":12)", R"({"ok":true,"id":12.5})", R"({"ok":true,"id":1,"id":2})",
	                         R"({"ok":true,"id":1,"sampled":false})", R"({"ok":true,"id":8}trailing)" })
		Run(bad, 0);
	g_testStatus = 429;
	Run(R"({"ok":true,"id":888})", 0);
	g_testStatus = 200;
	readError = true;
	Run(R"({"ok":true,"id":12345} )", 0);
	Run(R"({"ok":true,"id":123}  )", 0);
	readError = false;
	chunk = 1;
	Run(R"({"ok":true,"id":7})", 7);
	chunk = 10000;
	Run(std::string(R"({"ok":true,"id":1})") + std::string(5000, ' '), 0);
	char dir[MAX_PATH]{};
	const DWORD n = GetTempPathA(MAX_PATH, dir);
	if (!n || n >= MAX_PATH || !GetTempFileNameA(dir, "mcr", 0, g_pendingPath)) return 2;
	FILE *f = nullptr;
	if (fopen_s(&f, g_pendingPath, "wb") || !f) { DeleteFileA(g_pendingPath); return 2; }
	fputs("[AUTO-CRASH] Code=0xC0000005\r\nCode=0xC0000005 TID=9\r\n", f);
	fclose(f);
	Crash(skipped);
	Check(GetFileAttributesA(g_pendingPath) != INVALID_FILE_ATTRIBUTES, "sampled response deleted pending crash");
	Crash(R"({"ok":true,"id":77)");
	Check(GetFileAttributesA(g_pendingPath) != INVALID_FILE_ATTRIBUTES, "truncated response deleted pending crash");
	Crash(R"({"ok":true,"id":78})");
	Check(GetFileAttributesA(g_pendingPath) == INVALID_FILE_ATTRIBUTES, "stored crash did not clear pending file");
	DeleteFileA(g_pendingPath);
	printf("report acknowledgements: %d failures\n", errors);
	return errors ? 1 : 0;
}
