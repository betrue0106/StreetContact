#pragma once
#include "App.hpp"
#include <optional>

namespace sc {
// Only propose an explicit match. Never choose between two identical appearances.
inline std::optional<unsigned> reconnectIndex(const App& app, Ref ref, Word model, Appearance observed) {
    if (app.readOnly || !model || !(ref.a || ref.b) || !observed.outfit || !observed.visual) return {};
    std::optional<unsigned> match;
    for (unsigned i = 0; i < app.count(); ++i) {
        const auto& c = app.at(i);
        if (!c.persisted && c.ref == ref) return {};
        if (c.model != model || c.meet.appearance != observed) continue;
        if (match || !c.persisted || !validId(c.id)) return {};
        match = i;
    }
    return match;
}
// A legacy record can be upgraded only after a new, explicit photo confirmation.
// Match all saved hints and reject any ambiguous or already claimed identity.
inline std::optional<unsigned> upgradeIndex(const App& app,Ref ref,Word model,Appearance observed,OutfitKey key) {
    if(app.readOnly || !key.valid() || !model || ref==Ref{} || !observed.outfit) return {};
    std::optional<unsigned> found;
    for(unsigned i=0;i<app.count();++i) {
        const auto& c=app.at(i);
        if(c.ref==ref || (c.model==model && c.meet.outfitKey==key)) return {};
        if(c.model!=model || !c.meet.appearance.outfit || !c.meet.appearance.matches(observed)) continue;
        if(found || !c.persisted || c.meet.outfitKey.valid() || !validId(c.id)) return {};
        found=i;
    }
    return found;
}
inline bool confirmUpgrade(App& app,std::string_view expected,Ref ref,Word model,Appearance observed,OutfitKey key) {
    const auto i=upgradeIndex(app,ref,model,observed,key);
    if(!i || app.at(*i).id!=expected) return false;
    auto& c=app.edit(*i);
    c.meet.outfitKey=key;
    c.meet.appearance=observed;
    c.ref=ref;
    c.persisted=false;
    app.touch();
    return true;
}
// Ephemeral only. Keep the original portrait, history, name, model and first meeting.
inline bool reconnect(App& app, std::string_view expected, Ref ref, Word model, Appearance observed) {
    const auto i = reconnectIndex(app, ref, model, observed);
    if (!i || app.at(*i).id != expected) return false;
    auto& c = app.edit(*i);
    c.ref = ref;
    c.persisted = false;
    return true;
}
}  // namespace sc
