// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
// Regression test for World2DReproj tag buffer budget (broadcast single-anchor draws,
// maxUsedV+1 range compression, dynamic tag VB growth) and lazy GPU profiler (1024 spans).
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
#pragma comment(lib, "winhttp.lib")

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <d3d9.h>
#include <wrl/client.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "gfx/world2d_reproj.h"
#include "gfx/d3d11_cmd_stream.h"

namespace {

int g_fails = 0;

void Check(bool cond, const char *msg)
{
	if (!cond) {
		++g_fails;
		std::fprintf(stderr, "[FAIL] %s\n", msg);
	}
}

struct RhwVert {
	float x, y, z, rhw;
};

template<auto fn> struct UploadAccess {
	friend bool CallTryUpload(mc::gfx::World2DReproj &w, ID3D11DeviceContext *ctx, const uint16_t *t, uint32_t c, uint32_t &b) {
		return (w.*fn)(ctx, t, c, b);
	}
};
bool CallTryUpload(mc::gfx::World2DReproj &, ID3D11DeviceContext *, const uint16_t *, uint32_t, uint32_t &);
template struct UploadAccess<&mc::gfx::World2DReproj::TryUploadTags>;

template<auto fn> struct GrowAccess {
	friend void CallGrowTagVb(mc::gfx::World2DReproj &w) { (w.*fn)(); }
};
void CallGrowTagVb(mc::gfx::World2DReproj &);
template struct GrowAccess<&mc::gfx::World2DReproj::GrowTagVbIfNeeded>;

template<auto mAct, auto mPrev, auto mDelta, auto mCalc, auto mVpW, auto mVpH, auto mWpos, auto mView, auto mProj, auto mCam, auto mAnc, auto mAncCnt>
struct W2dSetupAccess {
	friend void SetupTestFrame(mc::gfx::World2DReproj &w2d, uint32_t vpW, uint32_t vpH)
	{
		w2d.*mAct   = true;
		w2d.*mPrev  = false;
		w2d.*mDelta = true;
		w2d.*mCalc  = true;
		w2d.*mVpW   = vpW;
		w2d.*mVpH   = vpH;
		w2d.*mWpos  = 0u;
		std::memset(&(w2d.*mView), 0, sizeof(D3DMATRIX));
		std::memset(&(w2d.*mProj), 0, sizeof(D3DMATRIX));
		(w2d.*mView)._11 = (w2d.*mView)._22 = (w2d.*mView)._33 = (w2d.*mView)._44 = 1.0f;
		(w2d.*mProj)._11 = 1.0f;
		(w2d.*mProj)._22 = 1.0f;
		(w2d.*mProj)._33 = 1.0f;
		(w2d.*mProj)._34 = 1.0f;
		(w2d.*mCam)[0] = (w2d.*mCam)[1] = (w2d.*mCam)[2] = 0.0f;

		std::memset(w2d.*mAnc, 0, sizeof(w2d.*mAnc));
		w2d.*mAncCnt = 2u;
		(w2d.*mAnc)[1].worldPos[0] = -1.0f; (w2d.*mAnc)[1].worldPos[1] = 0.0f; (w2d.*mAnc)[1].worldPos[2] = 10.0f;
		(w2d.*mAnc)[1].screenPos[0] = 400.0f; (w2d.*mAnc)[1].screenPos[1] = 300.0f;
		(w2d.*mAnc)[1].simDepthZ = 10.0f;
		(w2d.*mAnc)[1].flags = mc::gfx::kW2DKindCalcScreen;

		(w2d.*mAnc)[2].worldPos[0] = 1.0f; (w2d.*mAnc)[2].worldPos[1] = 0.0f; (w2d.*mAnc)[2].worldPos[2] = 10.0f;
		(w2d.*mAnc)[2].screenPos[0] = 900.0f; (w2d.*mAnc)[2].screenPos[1] = 300.0f;
		(w2d.*mAnc)[2].simDepthZ = 10.0f;
		(w2d.*mAnc)[2].flags = mc::gfx::kW2DKindCalcScreen;
	}
	friend void ResetWritePos(mc::gfx::World2DReproj &w2d) { w2d.*mWpos = 0u; }
};
void SetupTestFrame(mc::gfx::World2DReproj &, uint32_t, uint32_t);
void ResetWritePos(mc::gfx::World2DReproj &);
template struct W2dSetupAccess<
	&mc::gfx::World2DReproj::m_active,
	&mc::gfx::World2DReproj::m_hasPrevFrame,
	&mc::gfx::World2DReproj::m_deltaDirty,
	&mc::gfx::World2DReproj::m_hasCalcScreenAnchors,
	&mc::gfx::World2DReproj::m_vpW,
	&mc::gfx::World2DReproj::m_vpH,
	&mc::gfx::World2DReproj::m_tagWritePos,
	&mc::gfx::World2DReproj::m_simView,
	&mc::gfx::World2DReproj::m_simProj,
	&mc::gfx::World2DReproj::m_simCamPos,
	&mc::gfx::World2DReproj::m_anchors,
	&mc::gfx::World2DReproj::m_anchorCount>;

template<auto mReady, auto mVirt, auto mSlots, auto fnEnsure>
struct GpuProfAccess {
	friend bool IsGpuProfReady(const mc::gfx::D3D11Executor &e) { return e.*mReady; }
	friend void SetVirtGpu(mc::gfx::D3D11Executor &e, bool v) { e.*mVirt = v; }
	friend bool HasGpuProfQueries(const mc::gfx::D3D11Executor &e) {
		return (e.*mSlots)[0].disjoint != nullptr && (e.*mSlots)[0].ts[1024] != nullptr;
	}
	friend bool HasNoGpuProfQueries(const mc::gfx::D3D11Executor &e) {
		return (e.*mSlots)[0].disjoint == nullptr && (e.*mSlots)[0].ts[0] == nullptr;
	}
	friend void CallEnsureGpuProf(mc::gfx::D3D11Executor &e) { (e.*fnEnsure)(); }
};
bool IsGpuProfReady(const mc::gfx::D3D11Executor &);
void SetVirtGpu(mc::gfx::D3D11Executor &, bool);
bool HasGpuProfQueries(const mc::gfx::D3D11Executor &);
bool HasNoGpuProfQueries(const mc::gfx::D3D11Executor &);
void CallEnsureGpuProf(mc::gfx::D3D11Executor &);
template struct GpuProfAccess<
	&mc::gfx::D3D11Executor::m_gpuProfReady,
	&mc::gfx::D3D11Executor::m_isVirtualGpu,
	&mc::gfx::D3D11Executor::m_gpuProf,
	&mc::gfx::D3D11Executor::EnsureGpuProfilerReady>;

void WriteQuad(std::vector<RhwVert> &vb, uint32_t base, float x0, float y0, float x1, float y1)
{
	vb[base + 0] = { x0, y0, 0.5f, 1.0f };
	vb[base + 1] = { x1, y0, 0.5f, 1.0f };
	vb[base + 2] = { x1, y1, 0.5f, 1.0f };
	vb[base + 3] = { x0, y1, 0.5f, 1.0f };
}

} // namespace

int main()
{
	using Microsoft::WRL::ComPtr;
	using namespace mc::gfx;

	ComPtr<ID3D11Device> dev;
	ComPtr<ID3D11DeviceContext> ctx;
	Check(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
	                                  D3D11_SDK_VERSION, &dev, nullptr, &ctx)),
	      "Create WARP device");
	if (!dev || !ctx) return 1;

	World2DReproj w2d;
	Check(w2d.Init(dev.Get()), "World2DReproj::Init");
	SetupTestFrame(w2d, 1920u, 1080u);

	D3DMATRIX ident{};
	ident._11 = ident._22 = ident._33 = ident._44 = 1.0f;
	RECT fullSc{ 0, 0, 1920, 1080 };

	// 1. 100 single-anchor indexed draws inside a 3,020-vertex shared ImGui VB (Amazing CR pattern):
	constexpr uint32_t kSharedVerts = 3020u;
	std::vector<RhwVert> sharedVb(kSharedVerts, RhwVert{ 10.0f, 10.0f, 0.5f, 1.0f });
	WriteQuad(sharedVb, 2800u, 380.0f, 290.0f, 420.0f, 310.0f);
	const uint16_t quadIdx[6] = { 2800u, 2801u, 2802u, 2800u, 2802u, 2803u };

	uint32_t okCount = 0u;
	for (uint32_t i = 0u; i < 100u; ++i) {
		uint32_t tagBase = UINT32_MAX;
		const bool ok = w2d.TagIndexedDraw(
			ctx.Get(),
			reinterpret_cast<const uint8_t *>(sharedVb.data()), static_cast<uint32_t>(sharedVb.size() * sizeof(RhwVert)), sizeof(RhwVert),
			reinterpret_cast<const uint8_t *>(quadIdx), sizeof(quadIdx), DXGI_FORMAT_R16_UINT,
			D3DPT_TRIANGLELIST, 2u, 0, 0u, kSharedVerts, 0u,
			true, ident, 0u, 0u, 1920u, 1080u, false, fullSc, tagBase);
		if (ok && tagBase != UINT32_MAX && w2d.IsBroadcastTag(tagBase) && World2DReproj::TagBufferIndex(tagBase) == i)
			++okCount;
	}
	Check(okCount == 100u, "All 100 shared-VB single-anchor ImGui draws broadcast cleanly");
	Check(w2d.TagWritePos() == 100u, "100 shared-VB single-anchor draws consume exactly 100 tags (not 302,000)");

	// 2. Partial/mixed indexed draw (1 matched quad at verts 36..39 + 1 unmatched HUD quad at verts 0..3)
	// with numVertices=3020: must upload only maxUsedV+1 = 40 tags (not 3020) and NOT broadcast.
	WriteQuad(sharedVb, 0u, 1800.0f, 1000.0f, 1850.0f, 1030.0f);
	WriteQuad(sharedVb, 36u, 385.0f, 292.0f, 415.0f, 308.0f);
	const uint16_t mixedIdx[12] = { 0u, 1u, 2u, 0u, 2u, 3u, 36u, 37u, 38u, 36u, 38u, 39u };
	const uint32_t posBeforeMixed = w2d.TagWritePos();
	uint32_t mixedTagBase = UINT32_MAX;
	Check(w2d.TagIndexedDraw(
		ctx.Get(),
		reinterpret_cast<const uint8_t *>(sharedVb.data()), static_cast<uint32_t>(sharedVb.size() * sizeof(RhwVert)), sizeof(RhwVert),
		reinterpret_cast<const uint8_t *>(mixedIdx), sizeof(mixedIdx), DXGI_FORMAT_R16_UINT,
		D3DPT_TRIANGLELIST, 4u, 0, 0u, kSharedVerts, 0u,
		true, ident, 0u, 0u, 1920u, 1080u, false, fullSc, mixedTagBase),
		"Mixed matched/unmatched indexed draw succeeds");
	Check(mixedTagBase != UINT32_MAX && !w2d.IsBroadcastTag(mixedTagBase),
	      "Mixed matched/unmatched draw uses per-vertex tags (never broadcasts)");
	Check(w2d.TagWritePos() - posBeforeMixed == 40u,
	      "Mixed indexed draw compresses tag upload to maxUsedV+1 (40 instead of 3020)");

	// 3. TagVertsOnlyDraw with 4096 vertices uses 1 broadcast tag.
	std::vector<RhwVert> vOnlyVb(4096u, RhwVert{ 400.0f, 300.0f, 0.5f, 1.0f });
	vOnlyVb[0] = { 385.0f, 292.0f, 0.5f, 1.0f };
	vOnlyVb[1] = { 415.0f, 292.0f, 0.5f, 1.0f };
	vOnlyVb[2] = { 415.0f, 308.0f, 0.5f, 1.0f };
	const uint32_t posBeforeVOnly = w2d.TagWritePos();
	uint32_t vOnlyTag = UINT32_MAX;
	Check(w2d.TagVertsOnlyDraw(
		ctx.Get(),
		reinterpret_cast<const uint8_t *>(vOnlyVb.data()), static_cast<uint32_t>(vOnlyVb.size() * sizeof(RhwVert)), sizeof(RhwVert),
		4096u, 100u, true, ident, 0u, 0u, 1920u, 1080u, false, fullSc, vOnlyTag),
		"TagVertsOnlyDraw succeeds");
	Check(vOnlyTag != UINT32_MAX && w2d.IsBroadcastTag(vOnlyTag) && (w2d.TagWritePos() - posBeforeVOnly) == 1u,
	      "TagVertsOnlyDraw uses 1 broadcast tag instead of 4096");

	// 4. TagNonIndexedDraw with 200 triangles all on anchor 2 uses 1 broadcast tag.
	std::vector<RhwVert> nonIdxVb(600u);
	for (uint32_t t = 0u; t < 200u; ++t) {
		nonIdxVb[t * 3u + 0u] = { 885.0f, 292.0f, 0.5f, 1.0f };
		nonIdxVb[t * 3u + 1u] = { 915.0f, 292.0f, 0.5f, 1.0f };
		nonIdxVb[t * 3u + 2u] = { 915.0f, 308.0f, 0.5f, 1.0f };
	}
	const uint32_t posBeforeNonIdx = w2d.TagWritePos();
	uint32_t nonIdxTag = UINT32_MAX;
	Check(w2d.TagNonIndexedDraw(
		ctx.Get(),
		reinterpret_cast<const uint8_t *>(nonIdxVb.data()), static_cast<uint32_t>(nonIdxVb.size() * sizeof(RhwVert)), sizeof(RhwVert),
		D3DPT_TRIANGLELIST, 200u, 0u, true, ident, 0u, 0u, 1920u, 1080u, false, fullSc, nonIdxTag),
		"TagNonIndexedDraw succeeds");
	Check(nonIdxTag != UINT32_MAX && w2d.IsBroadcastTag(nonIdxTag) && (w2d.TagWritePos() - posBeforeNonIdx) == 1u,
	      "Uniform TagNonIndexedDraw uses 1 broadcast tag instead of 600");

	// 5. Dynamic growth when a genuinely huge mixed draw exceeds initial 131,072 capacity.
	std::vector<uint16_t> bigTags(200000u, 1u);
	uint32_t bigBase = UINT32_MAX;
	Check(!CallTryUpload(w2d, ctx.Get(), bigTags.data(), static_cast<uint32_t>(bigTags.size()), bigBase),
	      "Initial 131K buffer rejects 200K upload and records overflow demand");
	ResetWritePos(w2d);
	CallGrowTagVb(w2d);
	Check(w2d.TagCapacity() == 262144u, "GrowTagVbIfNeeded grows tag buffer to 262,144 tags");
	Check(CallTryUpload(w2d, ctx.Get(), bigTags.data(), static_cast<uint32_t>(bigTags.size()), bigBase) && bigBase == 0u,
	      "200K mixed-tag upload succeeds after dynamic tag VB growth");
	w2d.Shutdown();

	// 6. Lazy GPU profiler initialization & 1024-span capacity.
	auto *exec = new D3D11Executor();
	Check(exec->Init(dev.Get(), ctx.Get()), "D3D11Executor::Init on WARP");
	Check(!IsGpuProfReady(*exec) && HasNoGpuProfQueries(*exec),
	      "GPU profiler stays unallocated during normal gameplay (0 startup queries)");
	CallEnsureGpuProf(*exec);
	Check(!IsGpuProfReady(*exec) && HasNoGpuProfQueries(*exec),
	      "Virtual GPU (WARP) skips GPU profiler query allocation");
	SetVirtGpu(*exec, false);
	CallEnsureGpuProf(*exec);
	Check(IsGpuProfReady(*exec) && HasGpuProfQueries(*exec),
	      "EnsureGpuProfilerReady lazily allocates all 1024 span timestamp queries on hardware GPUs");
	exec->Shutdown();
	Check(!IsGpuProfReady(*exec) && HasNoGpuProfQueries(*exec),
	      "ShutdownGpuProfiler releases queries and resets m_gpuProfReady");
	delete exec;

	std::printf("world2d_tag_budget: failures=%d\n", g_fails);
	return g_fails ? 1 : 0;
}
