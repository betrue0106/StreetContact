#pragma once
#include <string>
namespace sc {
struct Message {
    bool mine = true;
    std::string text;   // UTF-8
    long long at = 0;   // secondes Unix
};
// 4.1.1 : champs reserves a la rencontre (facultatifs, vides tant qu'ils ne sont pas lus dans le jeu).
struct Meet {
    std::string place;      // nom du lieu
    bool hasPos = false;    // coordonnees du jeu presentes
    double x = 0, y = 0, z = 0;
    std::string gameDate;   // date/heure DANS le jeu (metAt est l'horloge reelle du PC)
};
}
