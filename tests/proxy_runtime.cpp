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
#include "core/debug_cpu_profiler.h"
#include "gfx/d3d11_cmd_stream.h"
#include "gfx/d3d11_presenter.h"
#include "gfx/d3d11_resources.h"
#include "gfx/world2d_reproj.h"
#include <unordered_map>
#include <cstdio>
#include <thread>
#include "gfx/d3d11_device9.h"
using namespace mc::gfx;

// Inspect private CPU state using an explicit instantiation, without changing production headers.
template<class Tag, auto member> struct Access {
	Access() { Tag::value=member; }
	static Access inst;
};
template<class Tag, auto member> Access<Tag,member> Access<Tag,member>::inst{};
struct Cur { inline static FrameCmdBuffer *ProxyD3D11Device9::*value{}; };
struct Pres { inline static D3D11Presenter ProxyD3D11Device9::*value{}; };
struct Drain { inline static void (ProxyD3D11Device9::*value)(){}; };
template struct Access<Cur, &ProxyD3D11Device9::m_curCmd>;
template struct Access<Pres, &ProxyD3D11Device9::m_presenter>;
template struct Access<Drain, &ProxyD3D11Device9::DrainAsyncUploads>;
struct StorageFailure { inline static bool FrameCmdBuffer::*value{}; };
template struct Access<StorageFailure, &FrameCmdBuffer::m_storageFailure>;
struct Removed {
	HRESULT GetDeviceRemovedReason() { return DXGI_ERROR_DEVICE_REMOVED; }
};
static volatile HRESULT observed = S_OK;
static HRESULT STDMETHODCALLTYPE AfterPresent(void *p, const void *, const void *, HWND, const void *)
{
	observed = static_cast<ProxyD3D11Device9 *>(p)->PresentInternal();
	RaiseException(0xE0000042, 0, 0, nullptr);
	return observed;
}


static int failures;
static void Check(bool ok, const char *why)
{
	if (!ok) { ++failures; std::printf("FAIL %s\n", why); }
}
#pragma comment(lib, "winhttp.lib")

struct Context { inline static ID3D11DeviceContext *D3D11Executor::*value{}; };
struct Upload { inline static void (D3D11Executor::*value)(const CmdUploadTex2D &, const uint8_t *){}; };
template struct Access<Context, &D3D11Executor::m_ctx>;
template struct Access<Upload, &D3D11Executor::UploadTex2DZeroStall>;

static void TestReadback(const CmdUploadTex2D &op, const uint8_t *src, const std::vector<uint8_t> &data)
{
	ID3D11Device *gpu = nullptr;
	op.tex->GetDevice(&gpu);
	ID3D11DeviceContext *ctx = nullptr;
	gpu->GetImmediateContext(&ctx);
	D3D11_TEXTURE2D_DESC t{};
	op.tex->GetDesc(&t);
	t.Usage = D3D11_USAGE_STAGING;
	t.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	t.BindFlags = 0;
	ID3D11Texture2D *staging = nullptr;
	if (SUCCEEDED(gpu->CreateTexture2D(&t, nullptr, &staging))) {
		const UINT block = (op.isBlockCompressed & 1u) ? 4u : 1u;
		const UINT unit = (op.rowPitch * block) / op.w;
		const UINT pitch = (t.Width >> op.subres) / block * unit;
		const UINT rows = (t.Height >> op.subres) / block;
		std::vector<uint8_t> image(pitch * rows, 0xAD);
		ctx->UpdateSubresource(op.tex, op.subres, nullptr, image.data(), pitch, 0);
		for (UINT y = 0; y < op.h / block; ++y)
			memcpy(image.data() + (y + op.y / block) * pitch + op.x / block * unit,
			       data.data() + y * op.rowPitch, op.rowPitch);

		// Guard the source tail even when testing a driver call that ignores the subrectangle.
		std::vector<uint8_t> padded(pitch * rows, 0);
		memcpy(padded.data(), src, data.size());
		auto *exec = new D3D11Executor;
		exec->*Context::value = ctx;
		(exec->*Upload::value)(op, padded.data());
		delete exec;
		ctx->CopyResource(staging, op.tex);
		D3D11_MAPPED_SUBRESOURCE mapped{};
		if (SUCCEEDED(ctx->Map(staging, op.subres, D3D11_MAP_READ, 0, &mapped))) {
			bool match = true;
			for (UINT y = 0; y < rows; ++y)
				match &= !memcmp(image.data() + y * pitch, static_cast<const uint8_t *>(mapped.pData) + y * mapped.RowPitch, pitch);
			Check(match, block == 4 ? "WARP BC blocks and border" : "WARP pixels and border");
			ctx->Unmap(staging, op.subres);
		} else Check(false, "WARP map");
		staging->Release();
	} else Check(false, "WARP staging");
	ctx->Release();
	gpu->Release();
}

static void TestUpload(ProxyD3D11Device9 *dev, FrameCmdBuffer *cmd, ID3D11Texture2D *tex,
                       D3DFORMAT fmt, UINT mip, UINT inset, UINT pitch, bool bc)
{
	D3DSURFACE_DESC d{};
	d.Width = d.Height = 64u >> mip;
	d.Format = fmt;
	d.Usage = D3DUSAGE_DYNAMIC;
	auto *s = new D11Surface9(dev, nullptr, tex, nullptr, nullptr, nullptr, mip, d, false);
	const UINT w = d.Width - inset, h = d.Height - inset;
	const UINT bytes = pitch * (bc ? (h + 3u) / 4u : h);
	std::vector<uint8_t> data(bytes);
	for (UINT i = 0; i < bytes; ++i) data[i] = static_cast<uint8_t>(i + i / pitch);
	auto record = [&] { dev->RecordUploadTex2D(s, tex, mip, inset, inset, w, h, data.data(), pitch, bc); };
	for (int i = 0; i < 2; ++i) {
		cmd->Reset(i + 1);
		if (!i) record();
		else {
			std::thread worker(record);
			worker.join();
			(dev->*Drain::value)();
		}
		if (cmd->CmdBytes() != sizeof(CmdHeader) + sizeof(CmdUploadTex2D)) { Check(false, "missing upload"); break; }
		CmdHeader header{};
		memcpy(&header, cmd->CmdData(), sizeof(header));
		CmdUploadTex2D op{};
		memcpy(&op, cmd->CmdData() + sizeof(header), sizeof(op));
		const UINT flags = (bc ? 1u : 0u) | (inset ? 0u : 2u) | (fmt == D3DFMT_A8R8G8B8 ? 4u : 0u);
		Check(header.op == CmdOp::UploadTex2D && op.isBlockCompressed == flags, "upload flags");
		Check(op.subres == mip && op.w == w && op.h == h && op.rowPitch == pitch, "upload layout");
		const bool intact = cmd->ArenaBytes() == bytes && op.arenaOff == 0 && !memcmp(data.data(), cmd->ArenaPtr(0), bytes);
		Check(intact, "upload bytes");
		if (intact && op.tex == tex && op.subres == mip && op.x == inset && op.y == inset &&
		    op.w == w && op.h == h && op.rowPitch == pitch && op.isBlockCompressed == flags)
			TestReadback(op, cmd->ArenaPtr(0), data);
		else Check(false, "invalid readback command");
	}
	cmd->Reset(3);
	s->Release();
}

static void TestCopy(ProxyD3D11Device9 *dev, FrameCmdBuffer *cmd, ID3D11Device *warp, ID3D11Texture2D *tex)
{
	D3D11_TEXTURE2D_DESC t{};
	tex->GetDesc(&t);
	t.Width = t.Height = 32;
	t.MipLevels = 2;
	ID3D11Texture2D *dstTex = nullptr;
	if (FAILED(warp->CreateTexture2D(&t, nullptr, &dstTex))) { Check(false, "mip test texture"); return; }
	const auto fmt = D3DFMT_A8R8G8B8;
	D11Texture9 src(nullptr, tex, nullptr, 64, 64, 3, 0, fmt, D3DPOOL_SYSTEMMEM, false);
	D11Texture9 dst(nullptr, dstTex, nullptr, 32, 32, 2, 0, fmt, D3DPOOL_DEFAULT, false);
	D11Texture9 missing(nullptr, nullptr, nullptr, 32, 32, 2, 0, fmt, D3DPOOL_DEFAULT, false);
	dstTex->Release();
	Check(FAILED(dev->UpdateTexture(&src, &missing)), "failed copy reaches caller");
	Check(FAILED(dev->UpdateTexture(&dst, &src)), "incompatible mip chain");
	auto copy = [&](bool partial) {
		cmd->Reset(4);
		Check(dev->UpdateTexture(&src, &dst) == D3D_OK, "aligned mip copy");
		UINT level = 0;
		for (size_t i = 0; i < cmd->CmdBytes();) {
			CmdHeader h{};
			memcpy(&h, cmd->CmdData() + i, sizeof(h));
			if (h.size < sizeof(h) || h.size > cmd->CmdBytes() - i) { Check(false, "command size"); break; }
			if (h.op == CmdOp::StretchRect && h.size == sizeof(h) + sizeof(CmdStretchRect)) {
				CmdStretchRect op{};
				memcpy(&op, cmd->CmdData() + i + sizeof(h), sizeof(op));
				Check(op.srcSubres == level + 1 && op.dstSubres == level && !op.forceBlit, "matching mip dimensions");
				if (partial) {
					const RECT expected{ 4 >> level, 4 >> level, 10 >> level, 10 >> level };
					Check(op.hasSrcRect && op.hasDstRect && EqualRect(&expected, &op.srcRect) && EqualRect(&op.dstRect, &expected), "scaled dirty area");
				} else Check(!op.hasSrcRect, "first copy initializes all pixels");
				++level;
			}
			i += h.size;
		}
		Check(level == 2, "both mip levels copied");
		cmd->Reset(5);
	};
	copy(false);
	RECT dirty{ 8, 8, 19, 19 };
	src.AddDirtyRect(&dirty);
	copy(true);
	Check(dev->UpdateTexture(&src, &dst) == D3D_OK && cmd->CmdBytes() == 0, "clean source has no work");
	cmd->Reset(6);
	D3DLOCKED_RECT lr{};
	Check(SUCCEEDED(src.LockRect(0, &lr, &dirty, 0)), "source writable");
	src.UnlockRect(0);
	copy(true);
	for (DWORD flags : { DWORD(D3DLOCK_NO_DIRTY_UPDATE), DWORD(D3DLOCK_READONLY) }) {
		Check(SUCCEEDED(src.LockRect(0, &lr, &dirty, flags)), "source lock without dirty tracking");
		src.UnlockRect(0);
		Check(SUCCEEDED(dev->UpdateTexture(&src, &dst)) && !cmd->CmdBytes(), "lock without dirty tracking skipped");
	}
	src.AddDirtyRect(&dirty);
	cmd->*StorageFailure::value = true;
	Check(FAILED(dev->UpdateTexture(&src, &dst)), "unrecordable copy reaches caller");
	copy(false);
	D11Texture9 cpu(nullptr, nullptr, nullptr, 32, 32, 1, 0, fmt, D3DPOOL_SYSTEMMEM, false);
	D11Texture9 cpu2(nullptr, nullptr, nullptr, 32, 32, 1, 0, fmt, D3DPOOL_DEFAULT, false);
	POINT edge{ 1, 0 };
	Check(FAILED(dev->UpdateSurface(cpu.Surface(0), nullptr, cpu2.Surface(0), &edge)), "no clipped destination");
	const RECT invalid{ -1, 0, 1, 1 };
	Check(FAILED(cpu.LockRect(0, &lr, &invalid, 0)), "invalid lock bounds");
}

static bool BadProfile(std::vector<uint8_t> &bytecode)
{
	__try {
		return !CompileHlsl(" ", 1, "main", nullptr, bytecode, true) && bytecode.empty();
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

static void TestFormats(ProxyD3D11Device9 *dev, FrameCmdBuffer *cmd, ID3D11Texture2D *tex)
{
	std::vector<uint8_t> bytecode{ 1 };
	Check(BadProfile(bytecode), "missing shader target rejects stale output");
	D3DSURFACE_DESC d{};
	d.Width = d.Height = 64;
	d.Format = D3DFMT_R5G6B5;
	d.Usage = D3DUSAGE_DYNAMIC;
	D11Surface9 source(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0, d, true);
	D11Surface9 dest(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0, d, true);
	if (!source.EnsureCpuBuf(true) || !dest.EnsureCpuBuf(true)) { Check(false, "CPU surface allocation"); return; }
	memset(source.CpuBuf().data(), 0xFF, source.CpuBuf().size());
	const RECT pixel{ 0, 0, 1, 1 };
	Check(SUCCEEDED(dev->UpdateSurface(&source, &pixel, &dest, nullptr)), "single 16-bit pixel copy");
	Check(dest.CpuBuf().data()[1] == 255 && !dest.CpuBuf().data()[2], "no row padding copied into next pixel");
	auto *surface = new D11Surface9(dev, nullptr, tex, nullptr, nullptr, nullptr, 0, d, true);
	auto convert = [&] {
		dev->RecordUploadTex2DConverted(surface, tex, 0, d.Format, 0, 0, 64, 64,
		                                source.CpuBuf().data(), source.CpuPitch());
	};
	for (int i = 0; i < 2; ++i) {
		cmd->Reset(7 + i);
		if (i) {
			std::thread worker(convert);
			worker.join();
			(dev->*Drain::value)();
		} else convert();
		if (cmd->CmdBytes() != sizeof(CmdHeader) + sizeof(CmdUploadTex2D)) { Check(false, "missing conversion"); break; }
		CmdUploadTex2D op{};
		memcpy(&op, cmd->CmdData() + sizeof(CmdHeader), sizeof(op));
		Check(op.isBlockCompressed == 6 && cmd->ArenaBytes() == 64 * 64 * 4, "converted BGRA upload retains staging flags");
	}
	cmd->Reset(9);
	surface->Release();
}

static void TestLargeUpload(ProxyD3D11Device9 *dev, FrameCmdBuffer *cmd, ID3D11Device *warp)
{
	D3D11_TEXTURE2D_DESC t{};
	t.Width = t.Height = 128;
	t.MipLevels = t.ArraySize = t.SampleDesc.Count = 1;
	t.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	ID3D11Texture2D *tex = nullptr;
	if (FAILED(warp->CreateTexture2D(&t, nullptr, &tex))) { Check(false, "large test texture"); return; }
	D3DSURFACE_DESC d{};
	d.Width = d.Height = t.Width;
	d.Format = D3DFMT_A8R8G8B8;
	d.Usage = D3DUSAGE_DYNAMIC;
	auto *s = new D11Surface9(dev, nullptr, tex, nullptr, nullptr, nullptr, 0, d, false);
	std::vector<uint8_t> data(65536, 0x37);
	cmd->Reset(10);
	std::thread worker([&] { dev->RecordUploadTex2D(s, tex, 0, 0, 0, 128, 128, data.data(), 512, false); });
	worker.join();
	memset(data.data(), 0, data.size());
	(dev->*Drain::value)();
	if (cmd->CmdBytes() == sizeof(CmdHeader) + sizeof(CmdUploadTex2D)) {
		CmdUploadTex2D op{};
		memcpy(&op, cmd->CmdData() + sizeof(CmdHeader), sizeof(op));
		Check(!cmd->ArenaBytes() && op.extData && op.extData[0] == 0x37 && op.extData[65535] == 0x37,
		      "command retains queued storage after producer returns");
	} else Check(false, "large upload missing");
	cmd->Reset(11);
	s->Release();
	tex->Release();
}

int main()
{
	ID3D11Device *warp = nullptr;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &warp, nullptr, nullptr))) return 2;
	D3D11_TEXTURE2D_DESC t{};
	t.Width = t.Height = 64;
	t.MipLevels = 3;
	t.ArraySize = t.SampleDesc.Count = 1;
	t.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	t.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	ID3D11Texture2D *tex = nullptr;
	if (FAILED(warp->CreateTexture2D(&t, nullptr, &tex))) return 2;
	auto *dev = new ProxyD3D11Device9(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, D3DCREATE_MULTITHREADED);
	auto *cmd = new FrameCmdBuffer;
	dev->*Cur::value = cmd;
	TestUpload(dev, cmd, tex, D3DFMT_A8R8G8B8, 0, 0, 256, false);
	TestUpload(dev, cmd, tex, D3DFMT_A8R8G8B8, 1, 4, 112, false);
	TestUpload(dev, cmd, tex, D3DFMT_X8R8G8B8, 0, 0, 256, false);
	for (bool bc1 : { true, false }) {
		t.Format = bc1 ? DXGI_FORMAT_BC1_UNORM : DXGI_FORMAT_BC3_UNORM;
		ID3D11Texture2D *compressed = nullptr;
		if (FAILED(warp->CreateTexture2D(&t, nullptr, &compressed))) { Check(false, "BC texture"); continue; }
		const auto format = bc1 ? D3DFMT_DXT1 : D3DFMT_DXT5;
		TestUpload(dev, cmd, compressed, format, 0, 0, bc1 ? 128u : 256u, true);
		TestUpload(dev, cmd, compressed, format, 1, 4, bc1 ? 56u : 112u, true);
		compressed->Release();
	}
	TestCopy(dev, cmd, warp, tex);
	TestFormats(dev, cmd, tex);
	TestLargeUpload(dev, cmd, warp);
	dev->*Cur::value = nullptr;
	delete cmd;
	int in[4]{ 11, 12, 13, 14 }, out[4]{};
	Check(FAILED(dev->SetVertexShaderConstantI(0, in, 1)) && FAILED(dev->GetVertexShaderConstantI(0, out, 1)), "unsupported VS int constants");
	Check(FAILED(dev->SetPixelShaderConstantI(0, in, 1)) && FAILED(dev->GetPixelShaderConstantI(0, out, 1)), "unsupported PS int constants");
	float plane[4]{ 1, 0, 0, 2 };
	Check(FAILED(dev->SetClipPlane(0, plane)) && FAILED(dev->GetClipPlane(0, plane)), "unsupported clip planes");
	UINT freq = 0;
	Check(FAILED(dev->SetStreamSourceFreq(1, D3DSTREAMSOURCE_INSTANCEDATA | 2u)) &&
	      SUCCEEDED(dev->SetStreamSourceFreq(1, 1)) && SUCCEEDED(dev->GetStreamSourceFreq(1, &freq)) && freq == 1, "stream frequency");
	Check(FAILED(dev->GetStreamSourceFreq(4, &freq)) && FAILED(dev->GetStreamSourceFreq(0, nullptr)), "stream range and pointer");
	Check(dev->SetRenderTarget(0, nullptr) == D3DERR_INVALIDCALL, "null primary RT");
	Check(dev->BeginScene() == D3D_OK && dev->BeginScene() == D3DERR_INVALIDCALL, "nested scene");
	Check(dev->EndScene() == D3D_OK && dev->EndScene() == D3DERR_INVALIDCALL, "unmatched EndScene");
	Removed removed;
	(dev->*Pres::value).TextureLoss().Observe(&removed, DXGI_ERROR_DEVICE_REMOVED);
	dev->SetDetourEntries(reinterpret_cast<void *>(&AfterPresent), nullptr, nullptr);
	const HRESULT hr = dev->Present(nullptr, nullptr, nullptr, nullptr);
	Check(observed == D3DERR_DEVICELOST && hr == observed, "interrupted Present preserves device loss");
	dev->Release();
	tex->Release();
	warp->Release();
	return failures != 0;
}
