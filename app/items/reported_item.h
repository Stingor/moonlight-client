#pragma once

// CE QU'UN JOURNAL DIT D'UN OBJET DU SAC : son nom complet, et sa balise de
// conversation.

#include <string>

#include "ro/sim/inventory.h"
#include "ro/vfs/item_link.h"
#include "ro/vfs/item_table.h"
#include "ro/vfs/item_words.h"

#include "items/creator_names.h"

namespace moonclient {

// LE NOM QU'UN JOURNAL ANNONCE : le bandeau d'obtention l'écrit, la
// conversation le recompose depuis `ReportedItemTag`.
//
// Complet, emplacements compris (« +7 Sword [3] »), et suivi de la marque
// d'un objet cassé. Le client d'origine y tait les emplacements ; on les montre,
// parce que c'est ce qui distingue deux gains du même objet (ADR 0096).
//
// ⚠ LE MÊME NOM DES DEUX CÔTÉS : ils annoncent le même gain à la même
// seconde, et deux orthographes se liraient comme deux objets. La balise se
// résout par `ComposeItemName`, emplacements montrés, comme ici.
[[nodiscard]] std::string ReportedItemName(const ro::sim::InventoryItem& item,
                                           const CreatorNames& creators,
                                           const ro::vfs::ItemTable& items,
                                           const ro::vfs::ItemWords& words);

// LE MÊME OBJET, POSÉ EN LIEN dans une ligne de conversation : la balise
// d'objet, suivie de la marque d'un objet cassé.
//
// ⚠ LE NOM N'EST PAS ÉCRIT ICI : la conversation le recompose depuis la balise,
// par le même chemin que `ReportedItemName` (emplacements compris, forgeron
// nommé). La balise porte raffinement, cartes, grade et options : cliquer
// ouvre la description de CET objet, pas celle de sa base.
//
// 🔴 SAUF UN OBJET NON IDENTIFIÉ, qui reste en texte : la balise se compose
// toujours identifiée, et le lien dirait ce que l'objet est.
[[nodiscard]] std::string ReportedItemTag(const ro::sim::InventoryItem& item,
                                          const ro::vfs::ItemTable& items,
                                          const ro::vfs::ItemWords& words);

// LA BALISE DE CHAT D'UN OBJET DU SAC : l'autre pont, dans l'autre sens.
//
// ⚠ ELLE PORTE L'OBJET DE QUELQU'UN, pas une entrée de catalogue : raffinement,
// cartes, grade et options voyagent avec. C'est toute la différence entre
// « Knife » et « +7 Poring Knife [3] » chez celui qui lit.
[[nodiscard]] ro::vfs::ItemLink ItemLinkOf(const ro::sim::InventoryItem& item);

}  // namespace moonclient
