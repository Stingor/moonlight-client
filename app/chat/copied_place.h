#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "ro/ui/rich_text.h"
#include "ro/vfs/item_link.h"

#include "chat/chat_monster_link.h"
#include "chat/chat_place_link.h"

namespace moonclient {

// ── LE LIEU QUE PORTE UN TEXTE COPIÉ ────────────────────────────────────────
//
// Deux balises désignent un lieu : le `<NAVI>texte<INFO>carte,x,y,…</INFO></NAVI>`
// des descriptions, des quêtes et des PNJ, et le `<NAVIL>` d'un lieu partagé
// dans la conversation. La PREMIÈRE du texte gagne, quelle qu'elle soit.
//
// ⚠ UNE RECHERCHE DE NAVIGATION N'EST PAS UN LIEU : un `<NAVI>` dont le
// cinquième champ demande une recherche n'a pas de destination, et se lit
// « rien ».
//
// ⚠ UN `<NAVIL>` GUIDE SANS OUVRIR LA FENÊTRE, comme son clic dans le fil : il
// vise sa case, ou la carte entière en (0, 0).
[[nodiscard]] std::optional<ro::ui::RichPlace> ReadCopiedPlace(std::string_view text);

// OÙ LE STAFF SE TÉLÉPORTE : la case visée, ou la carte seule quand le lien
// vise une carte ou un monstre — le serveur tire alors une case libre.
[[nodiscard]] PlaceLink WarpPlaceOf(const ro::ui::RichPlace& place);

// LE LIBELLÉ DU LIEU, en nom interne : « prontera 150,180 », ou « prontera »
// pour la carte entière. C'est ce que le filtre retrouve et que l'infobulle dit.
[[nodiscard]] std::string CopiedPlaceLabel(const ro::ui::RichPlace& place);

// L'ITEM QUE PORTE UN TEXTE COPIÉ, quelle que soit sa balise : un `<ITEML>`
// entier, raffinement et cartes compris, ou l'identifiant seul d'un
// `<ITEM>[nom]<INFO>id</INFO></ITEM>` de description. La PREMIÈRE gagne.
[[nodiscard]] std::optional<ro::vfs::ItemLink> ReadCopiedItem(std::string_view text);

// Le nom entre crochets d'un `<ITEM>[nom]…`, sans eux ; vide sans balise ou sans
// crochets.
[[nodiscard]] std::string_view CopiedItemShownName(std::string_view text);

// LE MONSTRE QUE PORTE UN TEXTE COPIÉ : le premier `<MOBL>` du texte, ou rien.
[[nodiscard]] std::optional<MonsterLink> ReadCopiedMonster(std::string_view text);

}  // namespace moonclient
