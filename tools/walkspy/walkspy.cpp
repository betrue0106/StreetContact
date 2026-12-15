// WalkSpy : outil de diagnostic en lecture seule (StreetContacts, 2026-12-15).
// Observe les natives de compagnon que les scripts du jeu appellent (Lucia et Jason qui marchent ensemble),
// 0.4.0 (15/12) : cibles = voiture, chauffeur, conduite, stationnement, descente (course RydeMe ou taxi).
// La liste de la marche (0.3.0) est gardee dans targets_marche.inc.
// pour reproduire ensuite exactement les memes appels. Aucun appel au jeu depuis les detours : on recopie
// les arguments, on appelle l'original, et le journal est ecrit plus tard depuis le tick.
// Ne s'active que sur l'image 1.0.2.1 attendue (adresses du catalogue VODKA).
#include <vise.hpp>
#include <windows.h>
#include <array>
#include <atomic>
#include <cstdarg>
#include <utility>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

struct Target {
    const char* name;
    std::uint64_t hash;
    std::uint64_t rva;
    unsigned cells;  // nombre de cellules d'arguments attendu (ragetools, arg_cells)
};
constexpr Target kTargets[] = {
#include "targets.inc"
};
constexpr unsigned kCount = sizeof(kTargets) / sizeof(kTargets[0]);
constexpr std::uint32_t kTimestamp = 0x6AF783D4;  // game_scarlett_master.exe 1.0.2.1

// --- capture, sans allocation ni appel au jeu ---
constexpr unsigned kCells = 28;
struct Record {
    unsigned target;
    std::uint32_t ok;  // 1 : copie reussie
    std::uint64_t head[4];
    std::uint64_t cells[kCells];
    std::uint64_t tick;
};
constexpr unsigned kRing = 512;
Record g_ring[kRing];
std::atomic<unsigned> g_write{0};
unsigned g_read = 0;
std::atomic<long> g_lock{0};
std::atomic<unsigned> g_seen[kCount];
std::atomic<unsigned> g_dropped{0};

// Gestionnaire RAGE : un seul argument (le contexte d'appel). On relaie aussi rdx, r8 et r9 et la valeur de
// retour par prudence, pour ne rien changer si un gestionnaire en utilisait davantage.
using Handler = std::uint64_t(void*, void*, void*, void*);
Handler* g_original[kCount]{};

// Copie protegee : une adresse invalide ne doit jamais faire planter le jeu.
bool copyCtx(void* ctx, Record& r) {
    __try {
        const auto* p = static_cast<const std::uint64_t*>(ctx);
        for (int i = 0; i < 4; ++i) r.head[i] = p[i];
        // Disposition observee sur 1.0.2.1 (essai du 15/12) : +0x00 = cellules d'arguments, +0x10 = nombre
        // d'arguments (egal a arg_cells). On ne lit que ce nombre de cellules, et seulement s'il est plausible.
        const auto* args = reinterpret_cast<const std::uint64_t*>(p[0]);
        const std::uint64_t count = p[2];
        if (args && count <= kCells) for (unsigned i = 0; i < count; ++i) r.cells[i] = args[i];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void capture(unsigned index, void* ctx) {
    const unsigned seen = g_seen[index].fetch_add(1);
    // 60 premiers appels de chaque native, puis 1 sur 100 (certaines sont appelees a chaque image).
    if (seen >= 60 && seen % 100 != 0) return;
    long expected = 0;
    if (!g_lock.compare_exchange_strong(expected, 1)) { g_dropped.fetch_add(1); return; }
    const unsigned w = g_write.load();
    if (w - g_read >= kRing) { g_lock.store(0); g_dropped.fetch_add(1); return; }
    Record& r = g_ring[w % kRing];
    std::memset(&r, 0, sizeof r);
    r.target = index;
    r.tick = GetTickCount64();
    r.ok = copyCtx(ctx, r) ? 1u : 0u;
    g_write.store(w + 1);
    g_lock.store(0);
}

template <unsigned I>
std::uint64_t detour(void* ctx, void* a2, void* a3, void* a4) {
    capture(I, ctx);
    return g_original[I](ctx, a2, a3, a4);
}
template <unsigned... I>
constexpr auto makeDetours(std::integer_sequence<unsigned, I...>) {
    return std::array<Handler*, sizeof...(I)>{&detour<I>...};
}
const auto kDetours = makeDetours(std::make_integer_sequence<unsigned, kCount>{});

vise::Host g_host(nullptr);
vise_handle_t g_tick{};
vise_handle_t g_hooks[kCount]{};
std::uint64_t g_lastPlayerLog = 0;

void logf(vise_log_level_t level, const char* fmt, ...) {
    char buf[1400];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    g_host.log(level, buf);
}

void logPlayer() {
    vise::NativeCall c;
    if (g_host.invoke_native(0x6471F11FF69D8A77ull, c) != VISE_OK || c.ctx.return_count < 2) return;  // PLAYER_PED_ID
    logf(VISE_LOG_INFO, "[WalkSpy] joueur=%016llX:%016llX",
         (unsigned long long)c.ctx.returns[0], (unsigned long long)c.ctx.returns[1]);
}

void VISE_CALL onTick(void*, double) {
    const std::uint64_t now = GetTickCount64();
    if (now - g_lastPlayerLog >= 10000) { g_lastPlayerLog = now; logPlayer(); }
    for (int budget = 0; budget < 16; ++budget) {
        long expected = 0;
        if (!g_lock.compare_exchange_strong(expected, 1)) return;
        if (g_read == g_write.load()) { g_lock.store(0); break; }
        Record r = g_ring[g_read % kRing];
        ++g_read;
        g_lock.store(0);
        const Target& t = kTargets[r.target];
        // En-tete brut : sert a confirmer la disposition (le nombre d'arguments doit valoir t.cells).
        char line[1300];
        int n = std::snprintf(line, sizeof line, "[WalkSpy] %s t=%llu ok=%u attendu=%u entete=%llX,%llX,%llX,%llX cellules=",
                              t.name, (unsigned long long)r.tick, r.ok, t.cells,
                              (unsigned long long)r.head[0], (unsigned long long)r.head[1],
                              (unsigned long long)r.head[2], (unsigned long long)r.head[3]);
        const unsigned shown = r.head[2] <= kCells ? unsigned(r.head[2]) : 0u;
        for (unsigned i = 0; i < shown && n > 0 && n < (int)sizeof line - 40; ++i) {
            const std::uint64_t v = r.cells[i];
            float f;
            const std::uint32_t lo = std::uint32_t(v);
            std::memcpy(&f, &lo, sizeof f);
            n += std::snprintf(line + n, sizeof line - n, "%s%llX(f=%g)", i ? " " : "", (unsigned long long)v, (double)f);
        }
        g_host.log(VISE_LOG_INFO, line);
    }
    if (const unsigned d = g_dropped.exchange(0)) logf(VISE_LOG_WARN, "[WalkSpy] %u captures perdues", d);
}

}  // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    const vise::Host api(host);
    if (const auto s = api.check(); s != VISE_OK) return s;
    if (g_host) return VISE_ERR_ALREADY_REGISTERED;
    if (!api.has_capability("script_tick") || !api.has_hooks() || !api.has_natives()) return VISE_ERR_NOT_SUPPORTED;
    vise_target_image_info_v1 image{sizeof image};
    if (api.target_image(&image) != VISE_OK || image.coff_timestamp != kTimestamp) {
        api.log(VISE_LOG_WARN, "[WalkSpy] image du jeu inattendue : aucun hook pose");
        return VISE_ERR_NOT_SUPPORTED;
    }
    if (const auto s = vise::fill_info(info, "WalkSpy", "0.4.0", "StreetContacts"); s != VISE_OK) return s;
    g_host = api;
    // Les adresses viennent du catalogue : on verifie que chaque hash est bien connu de l'hote.
    unsigned placed = 0;
    for (unsigned i = 0; i < kCount; ++i) {
        std::uint64_t resolved = 0;
        if (g_host.resolve_native_name(kTargets[i].name, &resolved) != VISE_OK ||
            resolved != kTargets[i].hash) {
            logf(VISE_LOG_WARN, "[WalkSpy] %s : hash inconnu de l'hote, ignore", kTargets[i].name);
            continue;
        }
        const auto s = g_host.register_hook<Handler>(kTargets[i].rva, kDetours[i], &g_original[i], &g_hooks[i]);
        if (s == VISE_OK) ++placed;
        else logf(VISE_LOG_WARN, "[WalkSpy] %s : hook refuse (code %d)", kTargets[i].name, int(s));
    }
    if (g_host.register_tick(onTick, nullptr, &g_tick) != VISE_OK) return VISE_ERR_NOT_SUPPORTED;
    logf(VISE_LOG_INFO, "[WalkSpy] 0.4.0 pret : %u/%u hooks poses", placed, kCount);
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    if (g_host.get() != host) return;
    g_host.unregister_tick(g_tick);
    for (unsigned i = 0; i < kCount; ++i)
        if (g_hooks[i].id) g_host.unregister_hook(g_hooks[i]);
    g_host = vise::Host(nullptr);
}
