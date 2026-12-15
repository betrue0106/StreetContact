#pragma once
#include <cstddef>
#include <string>
namespace sc {
struct Message {
    bool mine = true;
    std::string text;  // UTF-8
    long long at = 0;  // secondes Unix
};
// champs reserves a la rencontre (facultatifs, vides tant qu'ils ne sont pas lus dans le jeu).
struct Meet {
    std::string place;    // ancien champ, conserve dans contacts.json mais plus affiche
    bool hasPos = false;  // coordonnees du jeu presentes
    double x = 0, y = 0, z = 0;
    std::string gameDate;  // date/heure DANS le jeu (metAt est l'horloge reelle du PC)
};
// Identifiant de contact sur : sert de nom de fichier (photos\<id>.jpg), donc relu depuis le JSON il est
// verifie avant toute lecture/ecriture disque. Seuls A-Z a-z 0-9 - _ (1 a 64 caracteres) : ni "..", ni "\",
// ni "/", ni ":", ni caractere nul.
inline constexpr std::size_t kMaxIdLength = 64;
inline bool validId(const std::string& id) {
    if (id.empty() || id.size() > kMaxIdLength) return false;
    for (const char c : id) {
        const bool ok =
            (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok) return false;
    }
    return true;
}
}  // namespace sc
