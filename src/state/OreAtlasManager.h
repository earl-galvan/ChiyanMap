#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

// Ore Atlas: confirmed ores, read from chunks the client has received. Seed-predicted
// ores are not offered (StructureCatalog marks them Unavailable). This file holds the
// data only; the tick scan in hooks/PlayerHook.h reads the blocks on the client thread.
namespace OreAtlasManager {

enum class Ore : std::uint8_t { Coal, Copper, Iron, Gold, Redstone, Lapis, Diamond, Emerald, Quartz, NetherGold, AncientDebris, Count };
inline constexpr std::size_t kOreCount = static_cast<std::size_t>(Ore::Count);

struct Hit final {
    int x = 0, y = 0, z = 0;
    Ore ore = Ore::Coal;
    bool operator==(const Hit&) const = default;
};

struct Settings final {
    bool                        enabled = false;
    int                         radius  = 32; // blocks around the player
    int                         minY    = -64;
    int                         maxY    = 320;
    std::array<bool, kOreCount> ores{true, true, true, true, true, true, true, true, true, true, true};
};

[[nodiscard]] Settings GetSettings();
// Clamps the values; a new radius or Y-range drops the cache so chunks are scanned again.
void SetSettings(Settings settings);
[[nodiscard]] bool IsEnabled();

// The ore a block type name stands for, deepslate and lit variants included.
[[nodiscard]] std::optional<Ore> OreFromName(std::string_view blockName) noexcept;
[[nodiscard]] const char* OreTextKey(Ore ore) noexcept;
[[nodiscard]] std::array<std::uint8_t, 3> OreColor(Ore ore) noexcept;

// Scanner side (client thread).
[[nodiscard]] bool HasChunk(int dimension, int chunkX, int chunkZ);
void PutChunk(int dimension, int chunkX, int chunkZ, std::vector<Hit> hits);
// Drops other dimensions and chunks farther than `chunkRadius` (Chebyshev) from the center,
// so a chunk that comes back into range is scanned again as newly loaded.
void RetainAround(int dimension, int chunkX, int chunkZ, int chunkRadius);
// A block changed: keeps a scanned chunk's hits exact without scanning it again.
void OnBlockChanged(int dimension, int x, int y, int z, std::optional<Ore> ore);
void Clear();
// Bumped whenever the cache is dropped, so a scan started before it is discarded.
[[nodiscard]] std::uint64_t Generation();

// Render side: the hits of `dimension` that pass the ore filters, copied into `out` when
// anything changed since `revision` (then updated); false and `out` untouched otherwise.
bool Snapshot(int dimension, std::uint64_t& revision, std::vector<Hit>& out);

} // namespace OreAtlasManager
