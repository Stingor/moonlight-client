// LES TUILES DES ONGLETS D'OBJETS, debout et couchées.

#include <algorithm>
#include <array>
#include <cstddef>

#include <imgui.h>

#include "ro/render/skin_pieces.h"
#include "ro/ui/inventory_window.h"
#include "ro/ui/skin_art.h"
#include "ro/ui/skin_look.h"

#include "item_grid.h"

namespace ro::ui {
namespace {

using render::SkinPiece;

// Ce qu'une icône posée sur un cadre d'onglet laisse de chaque bord.
constexpr float kTabIconInsetPixels = 2.0F;

// LE CADRE VIERGE DES COFFRES, en texels de son image : un filet d'un texel, et
// un corps TRANSPARENT là où les autres onglets ont le leur peint en blanc. Au
// repos, le cadre s'arrête deux texels avant son bord ouvert — le côté de la
// table —, ouvert il va jusqu'au bord.
constexpr float kBlankTabFrameTexels = 1.0F;
constexpr float kBlankTabIdleShortfallTexels = 2.0F;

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

// LE CORPS DU CADRE VIERGE, peint sous lui comme celui des autres onglets l'est
// dans leur image : sans lui, le fond sombre de la fenêtre passerait au travers.
//
// ⚠ UN RECTANGLE RENTRÉ D'UN TEXEL SUFFIT : ses coins tombent sur le filet
// arrondi, que l'image peint par-dessus.
void DrawBlankTabBody(ImDrawList* into, ImVec2 min, ImVec2 max, float texel, bool active,
                      bool lying, ImU32 body) {
  const float frame = kBlankTabFrameTexels * texel;
  const float open_side =
      active ? 0.0F : (kBlankTabIdleShortfallTexels + kBlankTabFrameTexels) * texel;
  const ImVec2 from(min.x + frame, min.y + frame);
  const ImVec2 to =
      lying ? ImVec2(max.x - frame, max.y - open_side) : ImVec2(max.x - open_side, max.y - frame);
  into->AddRectFilled(from, to, body);
}

}  // namespace

ItemTabTilePieces ItemTabPiecesFor(ItemTab tab, const TabStripLook& look) {
  if (tab == ItemTab::kFavorite && !look.favorite_tinted) {
    return look.lying
               ? ItemTabTilePieces{SkinPiece::kTabHFavoritePlainOn,
                                   SkinPiece::kTabHFavoritePlainOff}
               : ItemTabTilePieces{SkinPiece::kTabFavoritePlainOn, SkinPiece::kTabFavoritePlainOff};
  }
  return look.lying ? ItemTabTilePieces{ItemTabPieceLying(tab, true), ItemTabPieceLying(tab, false)}
                    : ItemTabTilePieces{ItemTabPiece(tab, true), ItemTabPiece(tab, false)};
}

const SkinImage* PaintableItemTabTile(ItemTab tab, bool active, const SkinArt& art,
                                      const TabStripLook& look) {
  const ItemTabTilePieces pieces = ItemTabPiecesFor(tab, look);
  const SkinImage& image = art.Get(active ? pieces.on : pieces.off);
  const BlankTabIcons icons = IconsOnBlankTab(tab, look);
  if (!image.usable() || (icons.lit != nullptr && !icons.lit->usable())) {
    return nullptr;
  }
  return &image;
}

void PaintItemTabTile(ImDrawList* into, ItemTab tab, bool active, const SkinArt& art,
                      const TabStripLook& look, const SkinImage& tile, ImVec2 min, ImVec2 max) {
  const BlankTabIcons icons = IconsOnBlankTab(tab, look);
  const bool blank_frame = icons.lit != nullptr;
  if (blank_frame) {
    DrawBlankTabBody(into, min, max, (max.x - min.x) / tile.width, active, look.lying,
                     PaintedTint(MultiplyTint(kTabBodyColor, art.look().item_tab_tint)));
  }
  into->AddImage(tile.id, min, max, ImVec2(0.0F, 0.0F), ImVec2(1.0F, 1.0F),
                 PaintedTint(art.look().item_tab_tint));
  if (blank_frame) {
    const SkinImage& icon = active || !icons.idle->usable() ? *icons.lit : *icons.idle;
    const ImVec2 middle((min.x + max.x) * 0.5F, (min.y + max.y) * 0.5F);
    const float half = std::min(max.x - min.x, max.y - min.y) * 0.5F - kTabIconInsetPixels;
    into->AddImage(icon.id, ImVec2(middle.x - half, middle.y - half),
                   ImVec2(middle.x + half, middle.y + half));
  }
}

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
