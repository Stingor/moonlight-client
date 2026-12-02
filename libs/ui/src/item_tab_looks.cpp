// LES TUILES DES ONGLETS D'OBJETS, debout et couchées.

#include <algorithm>
#include <array>
#include <cstddef>

#include <imgui.h>

#include "ro/render/skin_pieces.h"
#include "ro/ui/inventory_window.h"

#include "item_grid.h"

namespace ro::ui {
namespace {

using render::SkinPiece;

struct TabLook {
  SkinPiece on;
  SkinPiece off;
};

const std::array<TabLook, kItemTabCount>& TabLooks() {
  static const std::array<TabLook, kItemTabCount> looks = {
      TabLook{SkinPiece::kTabAllOn, SkinPiece::kTabAllOff},
      TabLook{SkinPiece::kTabConsumableOn, SkinPiece::kTabConsumableOff},
      TabLook{SkinPiece::kTabEquipmentOn, SkinPiece::kTabEquipmentOff},
      TabLook{SkinPiece::kTabAmmoOn, SkinPiece::kTabAmmoOff},
      TabLook{SkinPiece::kTabEtcOn, SkinPiece::kTabEtcOff},
      TabLook{SkinPiece::kTabCardOn, SkinPiece::kTabCardOff},
      TabLook{SkinPiece::kTabFavoriteOn, SkinPiece::kTabFavoriteOff},
      TabLook{SkinPiece::kTabWeaponOn, SkinPiece::kTabWeaponOff},
      TabLook{SkinPiece::kTabArmorOn, SkinPiece::kTabArmorOff},
      // ⚠ L'APPARAT REPREND LA TUILE DE L'ÉQUIPEMENT, et ce n'est pas un repli :
      // `tab_cos` EST la tuile d'apparat, que le client donne aussi à l'onglet
      // « Equip » du sac. Deux onglets, une image — et deux fenêtres qui ne les
      // montrent jamais ensemble.
      TabLook{SkinPiece::kTabEquipmentOn, SkinPiece::kTabEquipmentOff},
      TabLook{SkinPiece::kTabCashOn, SkinPiece::kTabCashOff},
      // Le cadre vierge des coffres : l'icône d'œuf se pose dessus.
      TabLook{SkinPiece::kTabStorageOn, SkinPiece::kTabStorageOff},
      // Le même cadre vierge pour le sac de quête, sous son icône.
      TabLook{SkinPiece::kTabStorageOn, SkinPiece::kTabStorageOff},
  };
  return looks;
}

// Les mêmes, couchés. ⚠ L'ORDRE EST CELUI DE `ItemTab`, comme au-dessus : les
// deux tables s'indexent par le même rang, et les désaccorder donnerait à un
// onglet l'image de son voisin dans une seule des deux dispositions.
const std::array<TabLook, kItemTabCount>& LyingTabLooks() {
  static const std::array<TabLook, kItemTabCount> looks = {
      TabLook{SkinPiece::kTabHAllOn, SkinPiece::kTabHAllOff},
      TabLook{SkinPiece::kTabHConsumableOn, SkinPiece::kTabHConsumableOff},
      TabLook{SkinPiece::kTabHEquipmentOn, SkinPiece::kTabHEquipmentOff},
      TabLook{SkinPiece::kTabHAmmoOn, SkinPiece::kTabHAmmoOff},
      TabLook{SkinPiece::kTabHEtcOn, SkinPiece::kTabHEtcOff},
      TabLook{SkinPiece::kTabHCardOn, SkinPiece::kTabHCardOff},
      TabLook{SkinPiece::kTabHFavoriteOn, SkinPiece::kTabHFavoriteOff},
      TabLook{SkinPiece::kTabHWeaponOn, SkinPiece::kTabHWeaponOff},
      TabLook{SkinPiece::kTabHArmorOn, SkinPiece::kTabHArmorOff},
      TabLook{SkinPiece::kTabHEquipmentOn, SkinPiece::kTabHEquipmentOff},
      TabLook{SkinPiece::kTabHCashOn, SkinPiece::kTabHCashOff},
      TabLook{SkinPiece::kTabHStorageOn, SkinPiece::kTabHStorageOff},
      TabLook{SkinPiece::kTabHStorageOn, SkinPiece::kTabHStorageOff},
  };
  return looks;
}

}  // namespace

render::SkinPiece ItemTabPiece(ItemTab tab, bool active) {
  const TabLook& look = TabLooks()[static_cast<std::size_t>(tab)];
  return active ? look.on : look.off;
}

render::SkinPiece ItemTabPieceLying(ItemTab tab, bool active) {
  const TabLook& look = LyingTabLooks()[static_cast<std::size_t>(tab)];
  return active ? look.on : look.off;
}

BlankTabIcons IconsOnBlankTab(ItemTab tab, const TabStripLook& look) {
  if (tab == ItemTab::kPetEgg) {
    return {.lit = &look.pet_egg_icon, .idle = &look.pet_egg_icon_idle};
  }
  if (tab == ItemTab::kQuest) {
    return {.lit = &look.quest_icon, .idle = &look.quest_icon_idle};
  }
  return {};
}

// LA PASTILLE : un disque rouge cerclé de sombre, au coin haut-droit de la tuile.
void DrawItemTabBadge(ImVec2 tile_min, ImVec2 tile_max) {
  constexpr ImU32 kBadgeColor = IM_COL32(222, 46, 46, 255);
  constexpr ImU32 kBadgeRim = IM_COL32(40, 8, 8, 255);
  const float radius = std::max(3.0F, (tile_max.x - tile_min.x) * 0.16F);
  const ImVec2 at(tile_max.x - radius - 1.0F, tile_min.y + radius + 1.0F);
  ImDrawList* const into = ImGui::GetWindowDrawList();
  into->AddCircleFilled(at, radius + 1.0F, kBadgeRim);
  into->AddCircleFilled(at, radius, kBadgeColor);
}

}  // namespace ro::ui
