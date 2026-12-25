// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <atomic>
#include <stddef.h>
#include <stdint.h>

namespace mc::gfx {

// Pixels of a texture level whose CPU buffer was freed. They live in pagefile-backed sections, so a TDR
// can be recovered from without spending 32-bit address space on every texture.
struct TextureBackup {
	uint32_t chunk    = UINT32_MAX;
	uint32_t offset   = 0u;
	uint32_t capacity = 0u;
	uint32_t size     = 0u;

	bool Valid() const { return chunk != UINT32_MAX; }
};

// Enabled by TextureBackup=1, by an adapter known to reset, or by the first device loss of the session.
bool TextureBackupEnabled();
inline std::atomic<bool> g_textureBackupOn{ false };
inline void EnableTextureBackup() { g_textureBackupOn.store(true, std::memory_order_relaxed); }
// 128 MB Intel iGPUs reset (0x887A0020) in every #239 log, so waiting for the first loss costs all the textures.
constexpr bool AdapterNeedsTextureBackup(uint32_t vendorId, uint32_t vramMb) { return vendorId == 0x8086u && vramMb <= 128u; }

// The calls below may race for one backup: its fields are only touched under the storage lock.
// Replaces the previous contents. Returns false and leaves the backup empty when there is no room.
bool StoreTextureBackup(TextureBackup &backup, const void *data, size_t bytes);
// Updates [offset, offset+bytes) inside a totalSize-byte backup (allocating and zeroing untouched bytes on first write).
bool PatchTextureBackup(TextureBackup &backup, uint32_t totalSize, uint32_t offset, const void *data, size_t bytes);
uint32_t TextureBackupSize(const TextureBackup &backup);
bool LoadTextureBackup(const TextureBackup &backup, void *out, size_t bytes);
void FreeTextureBackup(TextureBackup &backup);

size_t TextureBackupReservedBytes();

} // namespace mc::gfx
