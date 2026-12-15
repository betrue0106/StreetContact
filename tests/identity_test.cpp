// Mesure d'identite : chaque native n'est appelee que confirmee, avec le bon nombre de cellules ;
// le texte du nom est lu sous protection (adresse invalide = rien, jamais de plantage).
#include "../src/IdentityProbe.hpp"
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failure line %d\n", __LINE__); std::exit(1); } } while(false)
using namespace sc;
static bool badText, unknownName;
static unsigned calls;
static const char kName[] = "Rhonda";
static vise_status_t VISE_CALL lookup(void*, vise_str_view_t name, uint64_t* hash) {
    const std::string_view n(name.data, name.len);
    if (unknownName && n == identity::kNatives[identity::Mass].name) return VISE_ERR_UNAVAILABLE;
    for (const auto& k : identity::kNatives)
        if (n == k.name) { *hash = k.hash; return VISE_OK; }
    return VISE_ERR_UNAVAILABLE;
}
static vise_status_t VISE_CALL capability(void*, vise_str_view_t, int32_t* yes) { *yes = 1; return VISE_OK; }
static vise_status_t VISE_CALL simulate(void*, uint64_t hash, vise_native_ctx_v1* ctx) {
    ++calls;
    auto& out = ctx->returns;
    const auto& a = ctx->args;
    ctx->return_count = 1;
    unsigned want = 0;
    for (const auto& k : identity::kNatives) if (k.hash == hash) want = k.cells;
    CHECK(want && ctx->arg_count == want);
    if (want >= 2) CHECK(a[0] == 11 && a[1] == 22);  // toujours la meme passante (2 cellules)
    switch (hash) {
    case identity::kNatives[identity::NameHash].hash:
        *reinterpret_cast<uint32_t*>(a[2]) = 0x1234;  // ecrit le type par le pointeur
        out[0] = 0xCAFEF00D; break;
    case identity::kNatives[identity::NameText].hash:
        out[0] = badText ? 0x20 : reinterpret_cast<uint64_t>(a[2] ? kName : "R2-D2!"); break;
    case identity::kNatives[identity::ModelName].hash: CHECK(a[0] == 0xABCD); out[0] = 7; break;
    case identity::kNatives[identity::Height].hash: out[0] = std::bit_cast<uint32_t>(1.68f); break;
    case identity::kNatives[identity::Mass].hash: out[0] = std::bit_cast<uint32_t>(58.5f); break;
    default: out[0] = 0x55; break;
    }
    return VISE_OK;
}
int main() {
    vise_host_api_v1 api{};
    api.size = sizeof(api);
    api.abi_major = VISE_ABI_MAJOR;
    api.abi_minor = VISE_ABI_MINOR;
    api.query_capability = capability;
    api.invoke_native = simulate;
    api.resolve_native_name = lookup;
    const vise::Host host(&api);
    Inv inv(host);
    const Ref ped{11, 22};
    const unsigned all = identity::verify(host);
    CHECK(all == (1u << identity::kCount) - 1);
    auto r = identity::read(inv, all, ped, 0xABCD);
    CHECK(r.nameHash == 0xCAFEF00D && r.nameType == 0x1234 && r.modelName == 7 && r.voice == 0x55);
    CHECK(r.personality == 0x55 && r.interaction == 0x55 && r.height == 1.68f && r.mass == 58.5f);
    CHECK(r.text[1] == "Rhonda" && r.text[0].empty() && !r.raw[0].empty());  // "R2-D2!" refuse
    for (bool c : r.called) CHECK(c);
    // Adresse invalide : rien de lu, aucun plantage.
    badText = true;
    r = identity::read(inv, all, ped, 0xABCD);
    CHECK(r.text[0].empty() && r.text[1].empty());
    char buf[8];
    CHECK(!identity::copyText(0x20, buf, sizeof buf) && !buf[0]);
    CHECK(!identity::copyText(0x7FF0'0000'0000ull, buf, sizeof buf) && !buf[0]);
    // Native absente du catalogue : jamais appelee.
    unknownName = true;
    const unsigned some = identity::verify(host);
    CHECK(!(some >> identity::Mass & 1u));
    calls = 0;
    r = identity::read(inv, some, ped, 0xABCD);
    CHECK(!r.called[identity::Mass] && r.mass == -1 && calls == identity::kCount);  // nom lu deux fois, masse jamais
    CHECK(identity::plausibleName("Zoé") && identity::plausibleName("Mary-Lou") && !identity::plausibleName("x") &&
          !identity::plausibleName("NAME_01"));
    std::puts("Identite OK");
}
