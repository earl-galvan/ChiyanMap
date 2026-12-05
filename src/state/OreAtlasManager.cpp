#include "state/OreAtlasManager.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <mutex>
#include <utility>

namespace OreAtlasManager {
namespace {

using ChunkKey = std::pair<int, int>;

std::mutex                              g_mutex;
Settings                                g_settings;
int                                     g_dimension = -1;
std::map<ChunkKey, std::vector<Hit>>    g_chunks;
std::uint64_t                           g_revision = 1;
std::uint64_t                           g_generation = 1;

[[nodiscard]] int ChunkOf(int block) noexcept { return block >> 4; }

} // namespace

Settings GetSettings() {
    std::lock_guard lock(g_mutex);
    return g_settings;
}

void SetSettings(Settings settings) {
    settings.radius = std::clamp(settings.radius, 16, 256);
    settings.minY   = std::clamp(settings.minY, -64, 320);
    settings.maxY   = std::clamp(settings.maxY, settings.minY, 320);
    std::lock_guard lock(g_mutex);
    if (settings.radius != g_settings.radius || settings.minY != g_settings.minY || settings.maxY != g_settings.maxY
        || !settings.enabled) {
        g_chunks.clear();
        ++g_generation;
    }
    g_settings = settings;
    ++g_revision;
}

bool IsEnabled() {
    std::lock_guard lock(g_mutex);
    return g_settings.enabled;
}

std::optional<Ore> OreFromName(std::string_view name) noexcept {
    if (name.starts_with("minecraft:")) name.remove_prefix(10);
    static constexpr std::pair<std::string_view, Ore> kNames[] = {
        {"coal_ore", Ore::Coal},          {"deepslate_coal_ore", Ore::Coal},
        {"copper_ore", Ore::Copper},      {"deepslate_copper_ore", Ore::Copper},
        {"iron_ore", Ore::Iron},          {"deepslate_iron_ore", Ore::Iron},
        {"gold_ore", Ore::Gold},          {"deepslate_gold_ore", Ore::Gold},
        {"redstone_ore", Ore::Redstone},  {"deepslate_redstone_ore", Ore::Redstone},
        {"lit_redstone_ore", Ore::Redstone}, {"lit_deepslate_redstone_ore", Ore::Redstone},
        {"lapis_ore", Ore::Lapis},        {"deepslate_lapis_ore", Ore::Lapis},
        {"diamond_ore", Ore::Diamond},    {"deepslate_diamond_ore", Ore::Diamond},
        {"emerald_ore", Ore::Emerald},    {"deepslate_emerald_ore", Ore::Emerald},
        {"quartz_ore", Ore::Quartz},      {"nether_gold_ore", Ore::NetherGold},
        {"ancient_debris", Ore::AncientDebris},
    };
    // Every ore name ends in "_ore" or is ancient debris: most blocks leave here.
    if (!name.ends_with("_ore") && name != "ancient_debris") return std::nullopt;
    for (const auto& [n, ore] : kNames)
        if (n == name) return ore;
    return std::nullopt;
}

const char* OreTextKey(Ore ore) noexcept {
    static constexpr const char* kKeys[kOreCount] = {
        "ORE_ATLAS_COAL", "ORE_ATLAS_COPPER", "ORE_ATLAS_IRON", "ORE_ATLAS_GOLD", "ORE_ATLAS_REDSTONE", "ORE_ATLAS_LAPIS",
        "ORE_ATLAS_DIAMOND", "ORE_ATLAS_EMERALD", "ORE_ATLAS_QUARTZ", "ORE_ATLAS_NETHER_GOLD", "ORE_ATLAS_ANCIENT_DEBRIS"};
    return kKeys[static_cast<std::size_t>(ore) % kOreCount];
}

std::array<std::uint8_t, 3> OreColor(Ore ore) noexcept {
    static constexpr std::array<std::uint8_t, 3> kColors[kOreCount] = {
        {{160, 160, 160}}, {{226, 128, 82}}, {{222, 182, 152}}, {{252, 222, 80}}, {{255, 48, 48}}, {{52, 96, 232}},
        {{84, 232, 232}},  {{48, 222, 96}},  {{244, 238, 228}}, {{255, 168, 40}}, {{164, 104, 76}}};
    return kColors[static_cast<std::size_t>(ore) % kOreCount];
}

bool HasChunk(int dimension, int chunkX, int chunkZ) {
    std::lock_guard lock(g_mutex);
    return dimension == g_dimension && g_chunks.contains({chunkX, chunkZ});
}

void PutChunk(int dimension, int chunkX, int chunkZ, std::vector<Hit> hits) {
    std::lock_guard lock(g_mutex);
    if (dimension != g_dimension) {
        g_chunks.clear();
        g_dimension = dimension;
    }
    g_chunks[{chunkX, chunkZ}] = std::move(hits);
    ++g_revision;
}

void RetainAround(int dimension, int chunkX, int chunkZ, int chunkRadius) {
    std::lock_guard lock(g_mutex);
    std::size_t removed = 0;
    if (dimension != g_dimension) {
        removed = g_chunks.size();
        g_chunks.clear();
        g_dimension = dimension;
    } else {
        removed = std::erase_if(g_chunks, [&](const auto& entry) {
            return std::max(std::abs(entry.first.first - chunkX), std::abs(entry.first.second - chunkZ)) > chunkRadius;
        });
    }
    if (removed) ++g_revision;
}

void OnBlockChanged(int dimension, int x, int y, int z, std::optional<Ore> ore) {
    std::lock_guard lock(g_mutex);
    if (dimension != g_dimension) return;
    auto found = g_chunks.find({ChunkOf(x), ChunkOf(z)});
    if (found == g_chunks.end()) return; // not scanned yet: the scan will see the block
    if (ore && (y < g_settings.minY || y > g_settings.maxY)) ore.reset();
    auto& hits = found->second;
    auto at = std::find_if(hits.begin(), hits.end(), [&](const Hit& h) { return h.x == x && h.y == y && h.z == z; });
    if (at != hits.end()) {
        if (ore && at->ore == *ore) return;
        hits.erase(at);
    } else if (!ore) {
        return;
    }
    if (ore) hits.push_back({x, y, z, *ore});
    ++g_revision;
}

void Clear() {
    std::lock_guard lock(g_mutex);
    g_chunks.clear();
    ++g_generation;
    ++g_revision;
}

std::uint64_t Generation() {
    std::lock_guard lock(g_mutex);
    return g_generation;
}

bool Snapshot(int dimension, std::uint64_t& revision, std::vector<Hit>& out) {
    std::lock_guard lock(g_mutex);
    if (revision == g_revision) return false;
    revision = g_revision;
    out.clear();
    if (!g_settings.enabled || dimension != g_dimension) return true;
    for (const auto& [key, hits] : g_chunks)
        for (const auto& hit : hits)
            if (g_settings.ores[static_cast<std::size_t>(hit.ore)]) out.push_back(hit);
    return true;
}

} // namespace OreAtlasManager
