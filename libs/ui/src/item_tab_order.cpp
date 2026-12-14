// L'ORDRE DES ONGLETS DES FENÊTRES D'OBJETS. Voir `ro/ui/item_tab_order.h`.

#include "ro/ui/item_tab_order.h"

#include <algorithm>
#include <cstring>
#include <optional>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/cart_window.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/storage_window.h"

#include "item_grid.h"
#include "ui_scale.h"

namespace ro::ui {
namespace {

// Ce qui sépare deux noms dans le fichier.
constexpr char kTabSeparator = ',';

// LA CHARGE D'UNE LIGNE TIRÉE : son rang dans la liste montrée. ⚠ JAMAIS
// TRADUITE : c'est une clé ImGui, que la cible compare.
constexpr const char* kTabRowPayload = "moonclient/rang-onglet";

// La largeur de la ligne qu'on tire, assez pour le plus long libellé du coffre.
constexpr float kTabRowWidthPixels = 150.0F;

// LE NOM D'UN ONGLET DANS LE FICHIER. Gravé : voir l'en-tête.
[[nodiscard]] std::string_view ItemTabKey(ItemTab tab) {
  switch (tab) {
    case ItemTab::kAll:
      return "all";
    case ItemTab::kConsumable:
      return "consumable";
    case ItemTab::kEquipment:
      return "equipment";
    case ItemTab::kAmmo:
      return "ammo";
    case ItemTab::kEtc:
      return "etc";
    case ItemTab::kCard:
      return "card";
    case ItemTab::kFavorite:
      return "favorite";
    case ItemTab::kWeapon:
      return "weapon";
    case ItemTab::kArmor:
      return "armor";
    case ItemTab::kCostume:
      return "costume";
    case ItemTab::kCash:
      return "cash";
    case ItemTab::kPetEgg:
      return "pet_egg";
    case ItemTab::kQuest:
      return "quest";
  }
  return "";
}

[[nodiscard]] std::optional<ItemTab> ItemTabOfKey(std::string_view key) {
  for (std::size_t rank = 0; rank < kItemTabCount; ++rank) {
    const auto tab = static_cast<ItemTab>(rank);
    if (ItemTabKey(tab) == key) {
      return tab;
    }
  }
  return std::nullopt;
}

[[nodiscard]] bool Holds(const ItemTabOrder& order, ItemTab tab) {
  return std::ranges::find(order.view(), tab) != order.view().end();
}

// Ajoute un onglet pas encore nommé, tant qu'il reste de la place.
void Append(ItemTabOrder& order, ItemTab tab) {
  if (order.count < order.tabs.size() && !Holds(order, tab)) {
    order.tabs[order.count] = tab;
    ++order.count;
  }
}

[[nodiscard]] std::string_view Trimmed(std::string_view text) {
  constexpr std::string_view kBlanks = " \t\r\n";
  const std::size_t first = text.find_first_not_of(kBlanks);
  if (first == std::string_view::npos) {
    return {};
  }
  return text.substr(first, text.find_last_not_of(kBlanks) - first + 1);
}

// L'ALLURE DES TUILES DE LA LISTE : celle de la bande debout de la fenêtre.
//
// ⚠ LE COFFRE PREND LE CŒUR SUR FOND BLANC, comme sa bande : voir
// `TabStripLook::favorite_tinted`. ⚠ L'ICÔNE AU REPOS SERT AUSSI D'ICÔNE ALLUMÉE :
// la liste ne montre que des onglets au repos, mais une tuile de cadre vierge ne
// se peint pas sans icône allumée.
[[nodiscard]] TabStripLook ListTileLook(ItemTabHost host, const ItemTabIcons& icons) {
  return TabStripLook{.favorite_tinted = host != ItemTabHost::kStorage,
                      .pet_egg_icon = icons.pet_egg,
                      .pet_egg_icon_idle = icons.pet_egg,
                      .quest_icon = icons.quest,
                      .quest_icon_idle = icons.quest};
}

// LA TUILE DEBOUT DE L'ONGLET AU REPOS, telle que la fenêtre la peint, dans un
// carré de la hauteur d'une ligne : c'est elle que le joueur reconnaît. Sans
// tuile, le carré reste vide et les libellés restent alignés.
void DrawTabTile(ItemTab tab, const SkinArt& art, const TabStripLook& look) {
  const float side = ImGui::GetFrameHeight();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(side, side));
  const SkinImage* const tile = PaintableItemTabTile(tab, /*active=*/false, art, look);
  if (tile == nullptr) {
    return;
  }
  // ⚠ AJUSTÉE SANS DÉFORMER : le sens le plus serré fixe l'échelle des deux.
  const float fit = std::min(side / tile->width, side / tile->height);
  const ImVec2 half(tile->width * fit * 0.5F, tile->height * fit * 0.5F);
  const ImVec2 middle(at.x + side * 0.5F, at.y + side * 0.5F);
  PaintItemTabTile(ImGui::GetWindowDrawList(), tab, /*active=*/false, art, look, *tile,
                   ImVec2(middle.x - half.x, middle.y - half.y),
                   ImVec2(middle.x + half.x, middle.y + half.y));
}

struct TabMove {
  std::size_t from = 0;
  std::size_t to = 0;
};

}  // namespace

std::span<const ItemTab> OrderableItemTabs(ItemTabHost host) {
  switch (host) {
    case ItemTabHost::kInventory:
      return InventoryTabs(/*quest_bag=*/true);
    case ItemTabHost::kCart:
      return CartTabs();
    case ItemTabHost::kStorage:
      return StorageTabs(/*quest_tab=*/true);
  }
  return {};
}

ItemTabOrder ArrangeItemTabs(std::span<const ItemTab> shown, const ItemTabOrder& order) {
  ItemTabOrder arranged;
  for (const ItemTab tab : order.view()) {
    if (std::ranges::find(shown, tab) != shown.end()) {
      Append(arranged, tab);
    }
  }
  for (const ItemTab tab : shown) {
    Append(arranged, tab);
  }
  return arranged;
}

void MoveItemTab(ItemTabOrder& order, std::size_t from, std::size_t to) {
  if (from >= order.count || to >= order.count || from == to) {
    return;
  }
  const auto begin = order.tabs.begin();
  const auto from_at = begin + static_cast<std::ptrdiff_t>(from);
  const auto to_at = begin + static_cast<std::ptrdiff_t>(to);
  if (from < to) {
    std::rotate(from_at, from_at + 1, to_at + 1);
  } else {
    std::rotate(to_at, from_at, from_at + 1);
  }
}

std::string ItemTabOrderText(const ItemTabOrder& order) {
  std::string text;
  for (const ItemTab tab : order.view()) {
    if (!text.empty()) {
      text += kTabSeparator;
    }
    text += ItemTabKey(tab);
  }
  return text;
}

ItemTabOrder ParseItemTabOrder(std::string_view text) {
  ItemTabOrder order;
  while (!text.empty()) {
    const std::size_t cut = text.find(kTabSeparator);
    const std::string_view key = Trimmed(text.substr(0, cut));
    if (const std::optional<ItemTab> tab = ItemTabOfKey(key)) {
      Append(order, *tab);
    }
    text = cut == std::string_view::npos ? std::string_view{} : text.substr(cut + 1);
  }
  return order;
}

bool DrawItemTabOrder(ItemTabHost host, ItemTabOrder& order, const SkinArt& art,
                      const ItemTabIcons& icons) {
  ItemTabOrder arranged = ArrangeItemTabs(OrderableItemTabs(host), order);
  const TabStripLook look = ListTileLook(host, icons);
  std::optional<TabMove> move;
  const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
  for (std::size_t rank = 0; rank < arranged.count; ++rank) {
    const ItemTab tab = arranged.tabs[rank];
    const char* const label = ItemTabLabel(tab);
    ImGui::PushID(static_cast<int>(tab));
    ImGui::BeginDisabled(rank == 0);
    if (ImGui::ArrowButton("##monter", ImGuiDir_Up)) {
      move = TabMove{.from = rank, .to = rank - 1};
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0.0F, gap);
    ImGui::BeginDisabled(rank + 1 == arranged.count);
    if (ImGui::ArrowButton("##descendre", ImGuiDir_Down)) {
      move = TabMove{.from = rank, .to = rank + 1};
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0.0F, gap);
    DrawTabTile(tab, art, look);
    ImGui::SameLine(0.0F, gap);
    // ⚠ LA LIGNE A LA HAUTEUR DES FLÈCHES : un libellé à la hauteur du texte
    // laisserait entre deux lignes un jour où le lâcher ne prend pas.
    ImGui::Selectable(label, false, ImGuiSelectableFlags_None,
                      ImVec2(Px(kTabRowWidthPixels), ImGui::GetFrameHeight()));
    if (ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload(kTabRowPayload, &rank, sizeof(rank));
      ImGui::TextUnformatted(label);
      ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget()) {
      if (const ImGuiPayload* const dropped = ImGui::AcceptDragDropPayload(kTabRowPayload);
          dropped != nullptr && dropped->DataSize == static_cast<int>(sizeof(std::size_t))) {
        std::size_t from = 0;
        std::memcpy(&from, dropped->Data, sizeof(from));
        move = TabMove{.from = from, .to = rank};
      }
      ImGui::EndDragDropTarget();
    }
    // ⚠ PAS PENDANT UN GLISSER : la bulle couvrirait la ligne qu'on vise.
    if (ImGui::GetDragDropPayload() == nullptr) {
      SkinTooltip(core::Tr("Tire la ligne sur une autre pour y déplacer l'onglet."));
    }
    ImGui::PopID();
  }
  if (!move.has_value() || move->from == move->to || move->from >= arranged.count) {
    return false;
  }
  MoveItemTab(arranged, move->from, move->to);
  order = arranged;
  return true;
}

}  // namespace ro::ui
