#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "ro/ui/inventory_window.h"
#include "ro/ui/skin_art.h"

namespace ro::ui {

// L'ORDRE DES ONGLETS DES TROIS FENÊTRES D'OBJETS — le sac, la charrette, le
// coffre —, que le joueur règle dans la page d'options de chacune.
//
// 🔴 UN ORDRE N'AJOUTE NI NE RETIRE RIEN. La fenêtre garde SA liste — le sac de
// quête paraît et disparaît avec le serveur, le coffre n'a pas d'« Equip » — et
// l'ordre ne fait que la trier : ce qu'il nomme et que la fenêtre ne montre pas
// est ignoré, ce que la fenêtre montre et qu'il ne nomme pas suit, dans l'ordre
// du client. Un fichier écrit à la main ne peut donc ni faire disparaître un
// onglet, ni en faire paraître un qui n'a rien à montrer.

enum class ItemTabHost : std::uint8_t {
  kInventory,
  kCart,
  kStorage,
};

// TOUS LES ONGLETS QU'UNE FENÊTRE PEUT MONTRER, dans l'ordre du client.
//
// ⚠ CELUI DE QUÊTE COMPRIS, même chez un serveur qui n'en a pas : le joueur lui
// donne sa place une fois, et il la prend le jour où il paraît.
[[nodiscard]] std::span<const ItemTab> OrderableItemTabs(ItemTabHost host);

// `shown` — ce que la fenêtre montre à cette image — trié selon `order`.
[[nodiscard]] ItemTabOrder ArrangeItemTabs(std::span<const ItemTab> shown,
                                           const ItemTabOrder& order);

// Déplace l'onglet du rang `from` au rang `to` ; ceux d'entre les deux glissent
// d'un cran pour lui faire place. Un rang hors de la liste ne fait rien.
void MoveItemTab(ItemTabOrder& order, std::size_t from, std::size_t to);

// ── LE FICHIER DE RÉGLAGES ───────────────────────────────────────────────────
//
// Des noms anglais séparés de virgules : « all,favorite,card ». 🔴 CES NOMS SONT
// GRAVÉS, et c'est pourquoi l'ordre ne s'écrit pas en rangs de l'énumération :
// un nom se relit dans un éditeur de texte, et il ne change pas de sens le jour
// où un onglet s'ajoute.
[[nodiscard]] std::string ItemTabOrderText(const ItemTabOrder& order);
// ⚠ UN NOM INCONNU OU REDIT EST SAUTÉ, sans faire échouer le reste : le fichier
// peut porter n'importe quoi, et perdre tout l'ordre pour une faute de frappe
// punirait plus que la faute.
[[nodiscard]] ItemTabOrder ParseItemTabOrder(std::string_view text);

// LES ICÔNES QUE LES ONGLETS DES ŒUFS ET DE QUÊTE POSENT SUR LE CADRE VIERGE,
// au repos. L'installation ne leur dessine pas de tuile : ce sont des icônes
// d'objets, qu'`app` charge. Absente, la ligne de l'onglet n'a pas d'image.
struct ItemTabIcons {
  SkinImage pet_egg;
  SkinImage quest;
};

// L'ÉDITEUR, DANS UNE PAGE D'OPTIONS : les onglets que la fenêtre de `host` peut
// montrer, rangés selon `order`, une ligne chacun, sous la tuile que la fenêtre
// leur donne. On en déplace un en tirant sa ligne sur une autre, ou par ses
// deux flèches.
//
// Rend vrai quand l'ordre a changé ; `order` porte alors la liste ENTIÈRE, si
// bien qu'un onglet absent de l'ancien ordre y est désormais nommé.
[[nodiscard]] bool DrawItemTabOrder(ItemTabHost host, ItemTabOrder& order, const SkinArt& art,
                                    const ItemTabIcons& icons);

}  // namespace ro::ui
