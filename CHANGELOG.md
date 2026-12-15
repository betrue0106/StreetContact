# Changelog

## 5.5.28 — Nouveaux prénoms et répliques variées

- 12 nouveaux prénoms pour les nouveaux contacts : Valentina, Camila, Aaliyah, Ashley, Gabriela, Imani, Madison, Sofia, Jasmine, Brooke, Kiara, Taylor. Les contacts déjà enregistrés gardent leur prénom.
- 120 nouvelles répliques : 5 par situation et par caractère (chaleureuse, sobre, taquine) au lieu d’une. La réplique change d’un message à l’autre et d’un contact à l’autre.

## 5.5.27 — Passante libérée après un rendez-vous à la maison

- Essai 5.5.26 : au rendez-vous « À la maison », la passante recréée n’entre jamais dans le groupe du joueur ; la libération de fin de rencontre était donc sautée et elle restait figée dans le hall. Elle est maintenant libérée dans ce cas aussi : promenade, puis rendue au jeu. L’arrêt de 750 ms qui suivait effaçait aussi la promenade : il n’est plus donné après une promenade.
- Sonde voiture (essai 5.5.26) : `VISE::_CREATE_VEHICLE` répond seulement « demande acceptée » (1 cellule, valeur 1), sans référence de la voiture. La sonde reste en place mais ne crée plus rien tant qu’une méthode d’identification sûre n’est pas trouvée.

## 5.5.26 — Sonde voiture + chauffeur

- Une seule fois par partie, au premier rendez-vous « À la maison » : création d’une voiture et d’un chauffeur sur une route à 120–260 m du joueur avec `VISE::_CREATE_VEHICLE` et `VISE::_CREATE_PED` (fonctions de VODKA), journal de ce que VODKA rend, chauffeur mis au volant puis renvoyé dans la circulation comme un taxi en fin de course, et les deux rendus au jeu. Modèles appris quand le joueur monte dans une voiture à 4 places ou un taxi. La passante arrive toujours à pied. Aucune recherche de voiture.
- Correction : une passante recréée par le mod restait figée sur place après la fin de la rencontre (essai 5.5.25 : sortie du groupe confirmée, mais aucune promenade lancée). Elle reçoit maintenant l’ordre de se promener (chaque échec est noté dans le journal), puis elle est rendue au jeu comme un passant ordinaire (`SET_PED_AS_NO_LONGER_NEEDED`, comme le jeu à la fin d’une course de taxi).

## 5.5.25 — Arrivée en voiture coupée

- Essai 5.5.24 : la recherche d’une voiture de la circulation (`GET_CLOSEST_VEHICLE`) a provoqué 23 accès mémoire interdits dans le jeu, rattrapés par VODKA, puis un arrêt du jeu (exception 0x80000003) une trentaine de secondes plus tard. L’arrivée en voiture est coupée (`kTrafficEnabled=false`) ; le rendez-vous « À la maison » se fait à pied, comme en 5.5.23. Le reste de la 5.5.24 est inchangé.

## 5.5.24 — Arrivée en voiture au domicile (expérimental)

- Rendez-vous « À la maison » : une fois la passante recréée, une voiture de la circulation avec chauffeur, hors de vue à 110-260 m, la prend à l’arrière, la conduit devant la porte, s’arrête ; elle descend et rejoint le joueur à pied ; le chauffeur repart dans la circulation. Sans voiture utilisable : arrivée à pied comme avant.
- Arguments relevés en jeu pendant une course de taxi (WalkSpy 0.4) : style de conduite 0x104083 (masque d’entiers comme GTA V), descente (ped, voiture, 1, 0, 0, 0), retour à la circulation comme le taxi.
- Transport : `TrafficRide.hpp` (Claude) ; déroulement et raccordement : `HomeRide.hpp`, `TrafficLink.hpp`, `HomeTransfer.hpp` (Codex). Étapes dans le journal sous `[Trajet]`. Test hors jeu `traffic_test`.

## 5.5.23 — Fin de rencontre avec une passante recréée

- Essai 5.5.22 : recréée visible, mais après « Attends ici », « Suis-moi » puis « Terminer la rencontre », elle restait liée au joueur. La libération vérifiait qu’elle n’était pas une entité de mission, ce qu’est toujours notre propre recréation : le retrait du groupe et du lien compagnon était sauté sans trace. Même exception que l’acquisition (5.5.21) pour la libération et pour la disponibilité devant la porte.

## 5.5.22 — Passante recréée visible

- Essai 5.5.21 : recréation, « En chemin », « Avec toi », marche et libération réussies, mais la passante était invisible (présence sensible, aucun rendu). Après création : rendue visible si le jeu l’a créée cachée, et attente (6 s au plus) que son apparence soit prête à l’affichage (`IS_PED_READY_TO_RENDER`). États écrits dans `[Recreation]`.

## 5.5.21 — La passante recréée n'est plus « protégée »

- Essai 5.5.20 : recréation confirmée (clés `…0401ff` / `…0403ff`, un octet), puis « Rencontre indisponible » (raison 6, protégée) : le personnage créé par le mod est une entité de mission. Pour une fiche recréée (poignée exacte de la tâche de création), ce marqueur n'est plus un refus.

## 5.5.20 — Recréation : endroit de secours

- Domicile : la recherche reste centrée sur le joueur (à 30 m de sa porte au plus), pour rester sous les contrôles à 44-45 m (revue Codex C022).
- Essai 5.5.19 en terrain ouvert : aucun endroit caché de 12 à 25 m en 60 s. Désormais, sans endroit caché, point de navmesh le plus proche à 8-35 m, tout de suite (méthode des exemples VODKA `ped_companions.luau`) ; le journal donne le nombre d’endroits refusés par raison.

## 5.5.19 — Recréation : tenue approchante acceptée

- Essai 5.5.18 : la passante était bien recréée près du joueur, mais refusée car sa clé de tenue différait de celle du F2. Même modèle et même table de tenue : acceptée ; les deux clés sont écrites une fois dans `vise.log` pour comparer.
- Rendez-vous au domicile : même recherche d’un endroit caché (12 à 25 m de la porte), au lieu de 5 m.

## 5.5.18 — Recréation à distance, caractère sans « … »

- Recréation d’une passante éloignée : l’endroit est cherché caché, de 12 à 25 m, dans huit directions (à 5 m, tout point était à l’écran : 60 s sans endroit en jeu). Chaque étape est écrite dans `vise.log` (`[Recreation]`).
- Caractère : « Fougueuse » remplace « Tempérament de feu » ; le texte des cases rétrécit au lieu d’être coupé par « … ».

## 5.5.17 — Libération complète du compagnon

- Fin de rencontre : si le jeu la garde encore dans le groupe compagnon du joueur (point turquoise, taxi refusé), retraits supplémentaires un par un (ordre inverse, suiveur, liste de la passante), arrêtés dès que la relecture confirme la sortie ; elle n’est plus alliée du joueur. Chaque étape est écrite dans `vise.log`.
- Supprimer le contact : la barre disparaît, remplacée par un simple compteur 3-2-1 dans une pastille ronde.

## 5.5.16 — Taille et caractère sur la fiche

- À l’enregistrement (F2), sa taille réelle et son caractère du jeu sont gardés avec le contact (`height_cm`, `character`).
- Fiche : date et heure de la rencontre, puis deux cases Taille et Caractère (Timide, Sûre d’elle…).
- Le ton de ses messages suit son caractère (timide : sobre ; sinon : taquine).
- Passante enregistrée pendant la partie puis retirée du monde par le jeu (trop loin) : elle est recréée au lieu de « Rencontre indisponible ».
- Passante accompagnée (groupe du jeu) : elle quitte son groupe d’origine, puis se lie au joueur (marche synchronisée pour toutes).
- Nouveau thème : verre noir brillant teinté violet, accent violet du logo, boutons et bulles en dégradé lumineux.
- Police Inter (licence OFL) fournie dans `plugins\StreetContacts\fonts`, Segoe UI Variable si elle manque.
- Aides clavier retirées du bas de l’écran (jeu à la manette).

## 5.5.15 — Mesure de l’identité (journal seulement)

- À l’enregistrement (F2), lecture seule de ce que le jeu sait de la passante : nom du jeu (identifiant et texte), voix, personnalité, taille, masse. Écrit dans `vise.log` (`[Identite+]`), rien n’est encore affiché ni enregistré.
- Chaque native est vérifiée par son nom au démarrage ; le texte est lu sous protection (`src/IdentityProbe.hpp`, test `identity_test`).

## 5.5.14 — Mode sombre, nouvelle icône, vraie fin de rencontre

- Téléphone en mode sombre façon iPhone ; police Segoe UI Variable (la plus proche de celle d’Apple).
- Nouvelle icône : bulle de message et cœur sur dégradé violet-rose (`tools/icon/make_icon.cpp`).
- Fin de rencontre : le contact sort vraiment du mode compagnon du jeu (plus de point turquoise sur la carte, taxi de nouveau possible).

## 5.5.13 — Téléphone façon iPhone

- Nouveau design : liste de contacts, fiche avec grande photo nette (les bandes floues des photos du jeu sont retirées), conversation façon iMessage, barre d’état, icônes.
- Conversation : « Contacter » → elle répond si elle est dispo → « Maintenant » ou « À la maison ». Plus de réglage d’heure.
- Fiche : Messages et Supprimer ; pendant une rencontre, Attends ici / Suis-moi et Terminer.
- Téléphone plus grand à l’écran (60 % de la hauteur).

## 5.5.12 — Arrivée et départ du contact

- Avec `buddy_natif`, le lien de compagnon est posé dès l’approche (25 m) : le jeu amène lui-même le contact, sans ordres successifs.
- Fin de rencontre : réactions normales rétablies et promenade, le contact ne reste plus figé.

## 5.5.11 — Marche comme Lucia (expérimental)

- Option `buddy_natif` : après l’entrée dans le groupe du joueur, le contact reçoit le même lien de compagnon que le jeu pose pour Lucia. La marche à deux est alors gérée par le jeu, sans rapprochement forcé.
- Le lien est retiré à la fin de la rencontre, avant la sortie du groupe. Diagnostic `[Groupe]` dans vise.log.

## 5.5.10 — Marche rapprochée

- Mesure de la distance en groupe et correction individuelle du côté où marche le contact en cas d’écart persistant.
- Ajustement du rythme de marche classique sans modifier les sièges ni le groupe.

## 5.5.9 — Trajet en groupe

- Maintien du groupe à la montée et pendant le trajet. Attribution d’une place passager sans ordre direct de montée.
- Contrôle du conducteur et de la place effectivement occupée.

## 5.5.8 — Départ à pied et trajet

- Option expérimentale groupe_natif pour la marche dans un groupe déjà dirigé par le joueur.

- Vérification du conducteur et blocage du changement automatique vers le volant pendant le trajet.

- Détection du départ à pied et relance si la passagère reste immobile.
- Confirmation des changements de véhicule et des pertes de siège avant de réagir.

## 5.5.7 — Marche et passagère

- Identification des automobiles par modèle. Vérification des places passager avant la montée.
- Suivi continu à proximité, avec moins de relances de la marche et une accélération plus progressive.

## 5.5.6 — Invitations

- Approche à 45 m maximum si la référence, le modèle et les données d’apparence concordent. Diagnostic des refus dans vise.log.

- Maintenant reste disponible sans limite de 30 secondes pour les contacts de la session. Les horaires restent facultatifs.

## 5.5.5 — Marche et voiture

- Marche à hauteur du joueur, allure adaptée à sa vitesse et passage derrière en cas de perte de visibilité.
- Attente en voiture distincte de la perte du joueur, nouvelles tentatives et diagnostic dans vise.log.

## 5.5.4 — conversations

- Trois tons stables par contact, délais personnalisés de 4, 6 ou 8 secondes et indicateur de saisie.
- Message une minute après une rencontre réussie, sauf annulation, interruption ou nouvelle invitation.
- Nouveaux dialogues en français. Les échanges déjà enregistrés restent inchangés.

## 5.5.3 — contacts et invitations

- Mise à jour facultative des anciennes fiches par photo confirmée, sans remplacement de la conversation.
- Une réponse à chaque invitation immédiate. Vérification du personnage pendant 10 s maximum dans la limite globale de 60 s.

## 5.5.2 — rendez-vous devant la maison

- Rayon de départ de 30 m, délai de grâce de 60 s puis attente de 8 min au point enregistré.
- Minuterie dans la conversation et trajet vers un point fixe.

## 5.5.1 — essai de marche à deux

- Marche à droite du joueur et maintien du suivi à proximité.
- Bouton « Inviter chez moi » sur la fiche et indication de Maj + F3.
- Diagnostic du rôle de groupe lors de la prise en charge du contact.

## 5.5.0 — version expérimentale pour essais en jeu

- Lots 0 à 8 réunis. Invitations par message, rendez-vous à domicile, suivi à pied et trajet en voiture.
- Capture et recréation de contacts avec clé de tenue sur la version 1.0.2.1 du jeu.
- Rattrapage hors champ réservé aux contacts recréés. Contrôles de l’identité et des ordres de rencontre.
- Les options expérimentales restent désactivées dans la configuration créée par défaut. Le paquet de test comporte un profil distinct qui les active.

## 5.4.1 — 2026-12-15

- Fiche du contact : seulement la date et l'heure de la rencontre. Le lieu et les coordonnées ne sont plus affichés ni enregistrés (ceux des anciens contacts restent dans `contacts.json`, sans être affichés).

## 5.4.0 — 2026-12-15

- Langues : interface traduite (français intégré, anglais, espagnol dans `lang\`), langue de Windows par défaut ou réglée dans `settings.ini` ; une traduction mal formée est ignorée (repli sur le français).
- Réglages `settings.ini` (langue, volume 0-100, muet), créé au premier lancement.
- Fiche : ← → (ou croix gauche/droite) pour passer au contact précédent/suivant.
- « Confirmer la suppression » expire après 3 s, avec compte à rebours.
- Sons : vérifiés au démarrage (son de remplacement si un fichier manque ou est abîmé), joués par ordre d'importance, volume et muet.
- Sécurité : identifiants de contact contrôlés (`contacts.json` modifié à la main ne peut plus viser un autre fichier), photo du jeu lue sans charger tout le fichier.
- Fiabilité : reconnexion au pont d'interface, nouvel essai d'envoi de l'image, cache des portraits sans verrouiller les fichiers.
- Dépôt : tests CMake/ctest, intégration continue GitHub, mise en forme clang-format, version unique dans `src/Version.hpp`.

## 5.3.0 — 2026-12-14

- Manette Xbox : XInput (sinon actions du jeu), commandes du jeu coupées tant que l'application est ouverte.
- Portraits : copie de la photo prise en jeu dans `photos\<id>.jpg`.
- Application « Glass » affichée à droite de l'écran, rendu procédural GDI+.
