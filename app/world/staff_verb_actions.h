#pragma once

// LES VERBES DU STAFF QUI PARTENT AU SERVEUR : le geste du menu d'entité,
// traduit en l'action que `ro/net/staff_requests.h` envoie.

#include "ro/net/staff_requests.h"

#include "world/entity_menu.h"

namespace moonclient {

// Un verbe sur un joueur. Tout verbe qui n'en est pas un rend le bannissement :
// l'appelant ne l'envoie que pour les verbes de ce sous-menu.
[[nodiscard]] ro::net::PlayerAdminAction PlayerAdminOf(EntityVerb verb);

// Un verbe sur un PNJ. Tout verbe qui n'en est pas un rend le rechargement.
[[nodiscard]] ro::net::NpcAdminAction NpcAdminOf(EntityVerb verb);

}  // namespace moonclient
