#include "storage_shelves.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/skin_look.h"
#include "ro/ui/skin_palette.h"
#include "ro/ui/skin_popup.h"
#include "ro/ui/skin_widgets.h"

#include "item_grid.h"

namespace ro::ui {
namespace {

using render::SkinPiece;

// La largeur du champ de saisie, en cadratins de la police courante : un nom de
// coffre en fait au plus vingt-trois, et la mesure suit l'échelle de
// l'interface.
constexpr float kShelfNameFieldEms = 12.0F;

// LE GABARIT D'UN ONGLET DE COFFRE quand l'installation n'a pas son art : les
// mesures du client (tabh_sto1.bmp), pour que la disposition ne bouge pas d'une
// installation à l'autre.
constexpr float kShelfTileWidthPixels = 27.0F;
constexpr float kShelfTileHeightPixels = 25.0F;
// Ce que le cadre garde pour lui, de chaque côté de ce qu'il porte.
constexpr float kShelfTileInsetPixels = 2.0F;
// Les onglets sont JOINTIFS : leurs cadres partagent un pixel de bord.
constexpr float kShelfTabOverlapPixels = -1.0F;
// L'épaisseur du bord de l'art, que le pont de l'onglet ouvert recouvre.
constexpr float kShelfBorderPixels = 1.0F;
// Le pont de l'onglet ouvert, et le corps de son art — le gris clair du cadre.
constexpr float kShelfBridgeInsetPixels = 1.0F;
constexpr float kShelfBridgeOverlapPixels = 2.0F;
constexpr ImU32 kShelfBridgeColor = IM_COL32(0xD1, 0xDC, 0xE8, 255);
// Ce que vaut l'unité dans un pourcentage de taille.
constexpr float kShelfPercentPerUnit = 100.0F;

// CE QUE LE MENU PREND EN PLUS DU THÈME, en cadratins de la police courante.
//
// ⚠ EN PLUS, ET NON À LA PLACE : il suit l'habillage comme le reste de la
// fenêtre, il s'en écarte juste d'un cheveu. Il porte trois réglages et un
// aperçu là où une liste de menu ne porte que des lignes, et la même marge y
// serre.
constexpr float kShelfMenuExtraRoomEms = 0.35F;

// LA MARGE ET L'ESPACEMENT DU THÈME, relevés AVANT que la bande ne les écrase.
//
// 🔴 LE MENU NAÎT DANS LA BANDE D'ONGLETS, qui met sa marge à zéro et son
// espacement au recouvrement d'un pixel pour coller ses tuiles. Le surgissant
// en HÉRITERAIT : son contenu au ras du cadre, ses lignes jointives. Les
// valeurs ne se codent pas en dur ici — relevées, elles suivent l'habillage.
struct ShelfMenuRoom {
  ImVec2 padding{};
  ImVec2 spacing{};
};

// L'ALLURE DE CET ONGLET SEUL : ses deux teintes et sa taille.
//
// 🔴 CHAQUE RÉGLAGE MONTRE LA VALEUR EN VIGUEUR — la sienne, ou la commune —,
// et le toucher la lui rend propre. « Commun » la rend au réglage de la page
// « Storage » : c'est lui le défaut, et l'onglet le suit de nouveau quand il
// change.
//
// ⚠ L'ALLURE PART ENTIÈRE dans l'action, et non champ par champ : un réglage
// rendu au commun et un autre touché dans la même image ne se perdent pas.
void DrawShelfLook(const StorageShelfView& shelf, const StorageShelfLook& common,
                   const SkinArt& art, StorageWindowAction& action) {
  ImGui::Separator();
  ImGui::TextDisabled("%s", core::Tr("Allure de cet onglet"));
  StorageShelfOwnLook edited = shelf.own_look;
  const StorageShelfLook shown = ShelfLookOf(common, shelf.own_look);
  bool touched = false;
  const auto follow_common = [&](const char* id, auto& field) {
    ImGui::SameLine();
    ImGui::PushID(id);
    ImGui::BeginDisabled(!field.has_value());
    if (SkinSmallButton(core::Tr("Commun"), art)) {
      field.reset();
      touched = true;
    }
    ImGui::EndDisabled();
    SkinTooltip(core::Tr("Rend ce réglage à celui de la page « Storage », commun aux onglets."));
    ImGui::PopID();
  };
  ImU32 open_tint = shown.open_tint;
  if (SkinColorSwatch(core::Tr("Teinte quand il est ouvert###teinte_ouverte"), &open_tint, art)
          .changed) {
    edited.open_tint = open_tint;
    touched = true;
  }
  follow_common("ouverte", edited.open_tint);
  ImU32 shut_tint = shown.shut_tint;
  if (SkinColorSwatch(core::Tr("Teinte quand il est fermé###teinte_fermee"), &shut_tint, art)
          .changed) {
    edited.shut_tint = shut_tint;
    touched = true;
  }
  follow_common("fermee", edited.shut_tint);
  int size_percent = shown.size_percent;
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * kShelfNameFieldEms);
  if (SkinSliderInt(core::Tr("Taille###taille_coffre"), &size_percent, kShelfTabLeastPercent,
                    kShelfTabMostPercent, art, "%d %%")) {
    edited.size_percent = size_percent;
    touched = true;
  }
  follow_common("taille", edited.size_percent);
  if (touched) {
    action.restyled_shelf = static_cast<int>(shelf.id);
    action.restyle = edited;
  }
}

// LE MENU D'UN ONGLET DE COFFRE : son nom, son icône et son allure.
//
// 🔴 CE QUE LE SERVEUR APPELLE « Storage Alt 3 » NE DIT RIEN au joueur qui en a
// fait son coffre à consommables. Le nom et l'icône sont donc à NOUS — aucun
// paquet ne part d'ici, et le serveur continue d'appeler ce coffre comme il
// veut.
//
// 🔴 DEUX FAÇONS DE DONNER L'ICÔNE, ET IL EN FAUT DEUX. On GLISSE un objet du
// coffre sur l'onglet quand on l'a sous les yeux ; on TAPE son identifiant quand
// on ne l'a pas — une icône qu'on ne possède plus, ou qu'on n'a jamais eue. Le
// glisser seul rendrait la seconde moitié impossible.
//
// ⚠ ET LE MENU ÉCRIT EN DIRECT, sans bouton de validation : l'onglet derrière
// le menu change sous les yeux, donc on voit ce qu'on règle. Le tampon part de
// ce que le coffre porte déjà.
//
// ⚠ UN NOM VIDE REND LE COFFRE À CELUI DU SERVEUR, et un identifiant nul lui
// retire son icône : c'est ainsi qu'on annule l'un ou l'autre, sans bouton de
// plus. « Réinitialiser » fait tout d'un coup, allure comprise.
void DrawShelfMenu(const StorageShelfView& shelf, StorageWindowState& state, const SkinArt& art,
                   ShelfMenuRoom room, StorageWindowAction& action) {
  if (state.naming_shelf != static_cast<int>(shelf.id)) {
    return;
  }
  // ⚠ `WindowPadding` N'EST LU QU'À LA CRÉATION de la fenêtre, `ItemSpacing` à
  // CHAQUE élément : les deux restent donc poussés jusqu'à `EndPopup`, et non
  // relâchés juste après `BeginPopup`.
  const float extra = ImGui::GetFontSize() * kShelfMenuExtraRoomEms;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(room.padding.x + extra, room.padding.y + extra));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(room.spacing.x, room.spacing.y + extra));
  if (!BeginSkinPopup("nommer")) {
    ImGui::PopStyleVar(2);
    return;
  }
  // 🔴 LE NOM DU SERVEUR EN TÊTE, AVEC SON NUMÉRO : une fois le coffre renommé,
  // c'est la seule chose qui dise lequel on est en train de régler.
  ImGui::TextDisabled(core::Tr("%s (id %u)"), std::string(shelf.name).c_str(),
                      static_cast<unsigned>(shelf.id));
  ImGui::Separator();

  const float field_width = ImGui::GetFontSize() * kShelfNameFieldEms;
  // ⚠ LE NOM DU SERVEUR SERT DE FILIGRANE : laisser le champ vide, c'est le
  // garder, et le filigrane le dit sans qu'une ligne de plus l'explique.
  ImGui::SetNextItemWidth(field_width);
  // 🔴 UNE PARTITION DU SERVEUR NE S'ÉCRIT QU'À LA FIN DE LA SAISIE (R5) : à
  // chaque touche, « Potions » faisait sept écritures en base.
  const bool name_typed = ImGui::InputTextWithHint(core::Tr("Nom"), std::string(shelf.name).c_str(),
                                                   state.shelf_name, sizeof(state.shelf_name));
  if (shelf.server_held ? ImGui::IsItemDeactivatedAfterEdit() : name_typed) {
    action.renamed_shelf = static_cast<int>(shelf.id);
  }

  // 🔴 LE CHAMP SANS SES BOUTONS (`step` nul), et les deux pas DESSINÉS ICI :
  // ceux d'ImGui sont du thème par défaut, bleus, et ils trahiraient l'habillage
  // au milieu d'une fenêtre qui n'en porte aucun. Le libellé se pose alors à la
  // main, à la droite du tout — la place que le champ lui donnait.
  ImGui::SetNextItemWidth(field_width);
  const bool icon_typed =
      ImGui::InputInt("##icone", &state.shelf_icon, /*step=*/0, /*step_fast=*/0);
  bool icon_changed = shelf.server_held ? ImGui::IsItemDeactivatedAfterEdit() : icon_typed;
  // ⚠ CARRÉS ET DE MÊME TAILLE : « - » est plus étroit que « + », et deux
  // boutons de largeurs différentes se liraient comme deux gestes différents.
  const float step_side = SkinSmallButtonHeight(art);
  const ImVec2 step_size(step_side, step_side);
  ImGui::SameLine();
  if (SkinSmallButton("-", art, step_size)) {
    --state.shelf_icon;
    icon_changed = true;
  }
  ImGui::SameLine();
  if (SkinSmallButton("+", art, step_size)) {
    ++state.shelf_icon;
    icon_changed = true;
  }
  ImGui::SameLine();
  // ⚠ CENTRÉ SUR LA LIGNE, PAS POSÉ EN HAUT : les deux pas sont plus hauts qu'une
  // ligne de texte, et le libellé pendrait à leur sommet.
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(core::Tr("Icône (id d'item)"));
  if (icon_changed) {
    // ⚠ UN IDENTIFIANT NÉGATIF N'EXISTE PAS, et le pas descend sous zéro : on
    // borne, plutôt que de demander une icône impossible.
    state.shelf_icon = std::max(state.shelf_icon, 0);
    action.decorated_shelf = static_cast<int>(shelf.id);
    action.decorate_item_id = static_cast<std::uint32_t>(state.shelf_icon);
  }

  // CE QUE L'ONGLET PORTERA, montré ici même.
  //
  // 🔴 TROIS ÉTATS ET NON DEUX : aucune icône demandée, une icône demandée que
  // l'installation n'a pas, et l'icône. Le deuxième se lirait « le réglage n'a
  // pas pris » s'il ressemblait au premier — alors que c'est l'identifiant qui
  // est faux.
  //
  // ⚠ SUR UNE PARTITION, un item lâché sur l'onglet S'Y RANGE (storage) ou S'Y
  // DÉPOSE (inventory, cart) : l'icône ne se choisit que par son identifiant.
  if (shelf.icon_item_id == 0) {
    ImGui::TextDisabled("%s", shelf.server_held
                                  ? core::Tr("Saisissez l'id d'un item pour prendre son icône.")
                                  : core::Tr("Glissez-y un item pour prendre son icône."));
  } else if (shelf.icon.usable()) {
    ImGui::Image(shelf.icon.id, ImVec2(shelf.icon.width, shelf.icon.height));
  } else {
    ImGui::TextDisabled("%s", core::Tr("Aucune icône pour cet identifiant."));
  }

  DrawShelfLook(shelf, state.shelf_look, art, action);

  if (SkinButton(core::Tr("Réinitialiser"), art)) {
    action.reset_shelf = static_cast<int>(shelf.id);
    state.naming_shelf = -1;
    ImGui::CloseCurrentPopup();
  }
  EndSkinPopup();
  ImGui::PopStyleVar(2);  // WindowPadding et ItemSpacing du surgissant
}

// LA RANGÉE DES COFFRES : UN ONGLET par coffre que le personnage peut ouvrir.
//
// 🔴 DES ONGLETS, ET NON DES BOUTONS. L'installation livre leur art —
// `tabh_sto1/2.bmp` — et c'est ce que montre le client : une rangée de cadres
// jointifs, dont celui qui est ouvert touche ce qu'il ouvre. En petits boutons
// du thème, la rangée passait pour une barre d'outils, et rien ne disait plus
// lequel était ouvert sinon la teinte d'un bouton.
//
// 🔴 CE SONT DES SESSIONS, ET NON DES ONGLETS DE FILTRE. Cliquer ici parle au
// SERVEUR — il referme l'un et ouvre l'autre —, là où la rangée du dessous ne
// fait que trier ce qui est déjà là. Les deux se ressemblent à l'œil et n'ont
// pas le même prix ; celle-ci est donc au-dessus, séparée.
//
// ⚠ ELLE NE PARAÎT PAS SOUS DEUX COFFRES. Un onglet unique n'offre aucun choix
// et prendrait une ligne à la table, qui en a six cents à montrer.
//
// ⚠ ET LE COFFRE OUVERT NE SE RECLIQUE PAS : le serveur ignore la demande, et
// l'onglet ouvert le dit déjà.
// LE GABARIT D'UN ONGLET, PRIS SUR L'ART — et le repli sur les mesures du
// client quand l'installation ne l'a pas, pour que la disposition ne bouge pas
// de l'une à l'autre.
//
// ⚠ DEUX JEUX D'IMAGES, ET CE NE SONT PAS LES MÊMES TOURNÉES : `tabh_sto*` pour
// la rangée (27 × 25), `tab_sto*` pour la colonne (23 × 27). Leur bord ouvert
// n'est pas du même côté.
//
// 🔴 À L'ÉCHELLE RÉGLÉE, ARRONDIE AU PIXEL : une tuile de 40,5 pixels poserait
// la suivante à cheval sur un pixel, et le bord partagé se dédoublerait.
[[nodiscard]] float ShelfScale(const StorageShelfLook& look) {
  return static_cast<float>(
             std::clamp(look.size_percent, kShelfTabLeastPercent, kShelfTabMostPercent)) /
         kShelfPercentPerUnit;
}

[[nodiscard]] float ScaledPixels(float pixels, float scale) { return std::round(pixels * scale); }

[[nodiscard]] ImVec2 ShelfTileSize(const SkinArt& art, bool lying, float scale) {
  const SkinImage& open_tile =
      art.Get(lying ? SkinPiece::kTabHStorageOn : SkinPiece::kTabStorageOn);
  if (open_tile.usable()) {
    return {ScaledPixels(static_cast<float>(open_tile.width), scale),
            ScaledPixels(static_cast<float>(open_tile.height), scale)};
  }
  return lying ? ImVec2(ScaledPixels(kShelfTileWidthPixels, scale),
                        ScaledPixels(kShelfTileHeightPixels, scale))
               : ImVec2(ScaledPixels(kShelfTileHeightPixels, scale),
                        ScaledPixels(kShelfTileWidthPixels, scale));
}

// UN ONGLET, TEL QU'IL SE DESSINE : son allure — la sienne ou la commune —, son
// échelle et sa taille à l'écran.
struct ShelfTile {
  StorageShelfLook look;
  float scale = 1.0F;
  ImVec2 size{};
};

[[nodiscard]] ShelfTile ShelfTileOf(const SkinArt& art, bool lying, const StorageShelfLook& common,
                                    const StorageShelfView& shelf) {
  ShelfTile tile{.look = ShelfLookOf(common, shelf.own_look)};
  tile.scale = ShelfScale(tile.look);
  tile.size = ShelfTileSize(art, lying, tile.scale);
  return tile;
}

// Ce qu'un onglet prend sur l'axe court de la bande, et sur son axe long.
[[nodiscard]] float AcrossOf(ImVec2 size, bool lying) { return lying ? size.y : size.x; }
[[nodiscard]] float AlongOf(ImVec2 size, bool lying) { return lying ? size.x : size.y; }

// LES ONGLETS DE LA BANDE, et leur place.
struct ShelfTiles {
  std::vector<ShelfTile> tiles;
  ShelfBand band;
};

[[nodiscard]] ShelfTiles ShelfTilesOf(const SkinArt& art, bool lying,
                                      const StorageShelfLook& common,
                                      std::span<const StorageShelfView> shelves) {
  ShelfTiles made;
  made.tiles.reserve(shelves.size());
  std::vector<ImVec2> sizes;
  std::vector<float> scales;
  sizes.reserve(shelves.size());
  scales.reserve(shelves.size());
  for (const StorageShelfView& shelf : shelves) {
    made.tiles.push_back(ShelfTileOf(art, lying, common, shelf));
    sizes.push_back(made.tiles.back().size);
    scales.push_back(made.tiles.back().scale);
  }
  made.band = PlaceShelfBand(sizes, scales, lying);
  return made;
}

void DrawShelfRow(StorageWindowState& state, const StorageWindowView& view, const SkinArt& art,
                  bool lying, float length, StorageWindowAction& action) {
  if (view.shelves.size() < 2) {
    return;
  }
  // 🔴 RELEVÉ AVANT TOUTE POUSSÉE : ce qui suit met la marge à zéro et
  // l'espacement au recouvrement pour coller les tuiles, et le menu d'un onglet
  // naît DEDANS.
  const ShelfMenuRoom room{.padding = ImGui::GetStyle().WindowPadding,
                           .spacing = ImGui::GetStyle().ItemSpacing};
  const SkinImage& open_tile =
      art.Get(lying ? SkinPiece::kTabHStorageOn : SkinPiece::kTabStorageOn);
  const SkinImage& shut_tile =
      art.Get(lying ? SkinPiece::kTabHStorageOff : SkinPiece::kTabStorageOff);
  // 🔴 CHAQUE ONGLET A SA TAILLE : voir `PlaceShelfBand`.
  const ShelfTiles placed = ShelfTilesOf(art, lying, state.shelf_look, view.shelves);
  const float thickness = placed.band.thickness;

  // 🔴 DEBOUT, LA COLONNE EST SON PROPRE ENFANT, de la hauteur de la table
  // qu'elle longe — comme la bande des catégories. Posée dans le flux, elle
  // s'arrêterait au premier onglet et la table descendrait sans elle.
  if (!lying) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
    if (!ImGui::BeginChild("coffres", ImVec2(thickness, length), ImGuiChildFlags_None,
                           ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
      ImGui::EndChild();
      ImGui::PopStyleVar();
      return;
    }
  }

  ImDrawList* const into = ImGui::GetWindowDrawList();
  // ⚠ LES ONGLETS SE POSENT À LA MAIN, et non par le flux : deux onglets de
  // tailles différentes ne s'alignent pas sur la même ligne de base. Rien ne
  // sépare deux éléments posés ainsi.
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  ImVec2 open_min;
  ImVec2 open_max;
  ShelfTile open_tile_look;
  bool open_shown = false;
  for (std::size_t rank = 0; rank < view.shelves.size(); ++rank) {
    const StorageShelfView& shelf = view.shelves[rank];
    const ShelfTile& tile = placed.tiles[rank];
    const ShelfSpot& spot = placed.band.spots[rank];
    // ⚠ L'ENCART ET LE LIBELLÉ GRANDISSENT AVEC L'ONGLET.
    const float inset = ScaledPixels(kShelfTileInsetPixels, tile.scale);
    const float label_size = ImGui::GetFontSize() * tile.scale;
    const float overlap = spot.overlap;
    const ImVec2 at(origin.x + spot.at.x, origin.y + spot.at.y);

    ImGui::PushID(static_cast<int>(shelf.id));
    const bool active = shelf.id == view.open_shelf;
    const ImVec2 corner(at.x + tile.size.x, at.y + tile.size.y);
    ImGui::SetCursorScreenPos(at);
    ImGui::InvisibleButton("coffre", tile.size);
    const bool own_pixel = OwnsTabPixel(corner, lying, overlap);
    const bool hovered = ImGui::IsItemHovered() && own_pixel;
    if (ImGui::IsItemClicked() && own_pixel && !active) {
      action.chose_shelf = static_cast<int>(shelf.id);
    }
    const ImU32 tint = active ? tile.look.open_tint : tile.look.shut_tint;
    if (const SkinImage& shown = active ? open_tile : shut_tile; shown.usable()) {
      into->AddImage(shown.id, at, corner, ImVec2(0.0F, 0.0F), ImVec2(1.0F, 1.0F),
                     PaintedTint(tint));
    } else {
      into->AddRectFilled(
          at, corner,
          PaintedTint(MultiplyTint(active ? art.look().active_tab : art.look().idle_tab, tint)));
    }
    // 🔴 L'ICÔNE CHOISIE PREND TOUTE LA PLACE, et c'est tout l'objet du réglage :
    // on reconnaît son coffre à une potion rouge sans lire un mot. Sans icône,
    // c'est le nom du joueur — ou le NUMÉRO, qui tient toujours.
    if (shelf.icon.usable()) {
      const ImVec2 middle((at.x + corner.x) * 0.5F, (at.y + corner.y) * 0.5F);
      const float side = std::min(tile.size.x, tile.size.y) - 2.0F * inset;
      into->AddImage(shelf.icon.id, ImVec2(middle.x - side * 0.5F, middle.y - side * 0.5F),
                     ImVec2(middle.x + side * 0.5F, middle.y + side * 0.5F));
    } else {
      const std::string label = shelf.own_name.empty() ? std::to_string(static_cast<int>(shelf.id))
                                                       : std::string(shelf.own_name);
      // ⚠ LE LIBELLÉ GRANDIT AVEC L'ONGLET : à la taille de la police, il
      // flotterait au milieu d'un cadre deux fois plus grand que lui.
      ImFont* const font = ImGui::GetFont();
      const ImVec2 text = font->CalcTextSizeA(label_size, FLT_MAX, 0.0F, label.c_str());
      // ⚠ ROGNÉ AU CADRE : un nom de joueur peut dépasser, et il déborderait sur
      // l'onglet voisin.
      into->PushClipRect(ImVec2(at.x + inset, at.y), ImVec2(corner.x - inset, corner.y), true);
      into->AddText(font, label_size,
                    ImVec2((at.x + corner.x - text.x) * 0.5F, (at.y + corner.y - text.y) * 0.5F),
                    active || hovered ? art.look().text : art.look().faint_text, label.c_str());
      into->PopClipRect();
    }
    // Le survol éclaircit, comme une case d'objet — jamais le bleu du thème.
    if (hovered && !active) {
      into->AddRectFilled(at, corner, kItemHoverVeil);
    }
    // 🔴 L'INFOBULLE PORTE LE NOM DU SERVEUR, et le nom du joueur quand il y en
    // a un : c'est la seule chose qui dise quel coffre est sous le curseur,
    // puisque l'onglet, lui, ne montre qu'une icône ou un numéro.
    if (hovered) {
      if (shelf.own_name.empty()) {
        SkinTooltip(std::string(shelf.name).c_str());
      } else {
        SkinTooltip((std::string(shelf.own_name) + " (" + std::string(shelf.name) + ")").c_str());
      }
    }
    // ⚠ LA CIBLE SE POSE SUR LE DERNIER ÉLÉMENT SOUMIS, donc juste après le
    // bouton : on LÂCHE un objet du coffre sur un onglet pour lui prendre son
    // icône, sans avoir à taper son identifiant.
    if (ImGui::BeginDragDropTarget()) {
      if (const ImGuiPayload* dropped = ImGui::AcceptDragDropPayload(kItemDragPayload);
          dropped != nullptr && dropped->DataSize == static_cast<int>(sizeof(ItemDrag))) {
        ItemDrag carried;
        std::memcpy(&carried, dropped->Data, sizeof(carried));
        // 🔴 SUR UN ONGLET-PARTITION, UN OBJET DU COFFRE S'Y RANGE : c'est le
        // geste qu'on attend d'un onglet de classement. L'icône se choisit alors
        // dans le menu du clic droit, ou en lâchant un objet du sac.
        if (view.partition_shelves && carried.from == ItemHolder::kStorage) {
          if (!active) {
            action.partition_slot = carried.client_slot;
            action.partition_to = static_cast<int>(shelf.id);
          }
        } else if (view.partition_shelves &&
                   (carried.from == ItemHolder::kInventory || carried.from == ItemHolder::kCart)) {
          // 🔴 UN ITEM DE L'INVENTORY OU DU CART S'Y DÉPOSE, comme lâché sur la
          // fenêtre, mais dans CETTE partition : `app` la choisit d'abord.
          action.received = ItemTransferAsk{
              .from = carried.from, .to = ItemHolder::kStorage, .client_slot = carried.client_slot};
          action.deposit_partition = static_cast<int>(shelf.id);
        } else {
          action.decorated_shelf = static_cast<int>(shelf.id);
          action.decorate_item_id = carried.item_id;
        }
      }
      ImGui::EndDragDropTarget();
    }
    // LE CLIC DROIT OUVRE LE RENOMMAGE. ⚠ AU RELÂCHEMENT, comme partout dans
    // cette fenêtre : le surgissant naît à l'image suivante, et parti de
    // l'enfoncement il naîtrait derrière la fenêtre qui reprend le premier plan.
    if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
      state.naming_shelf = static_cast<int>(shelf.id);
      // ⚠ LE TAMPON PART DU NOM DU JOUEUR, pas de celui du serveur : on corrige
      // ce qu'on a écrit, et une page blanche est ce qu'on obtient quand on n'a
      // rien écrit.
      // 🔴 SAUF POUR UNE PARTITION : son nom est au serveur, et le menu part de
      // lui (R5) — vide, le champ effaçait le nom au premier envoi.
      const std::string_view start = shelf.server_held ? shelf.held_name : shelf.own_name;
      const std::size_t fits = std::min(start.size(), sizeof(state.shelf_name) - 1);
      std::memcpy(state.shelf_name, start.data(), fits);
      state.shelf_name[fits] = '\0';
      state.shelf_icon = static_cast<int>(shelf.icon_item_id);
      ImGui::OpenPopup("nommer");
    }
    if (active) {
      open_min = at;
      open_max = corner;
      open_tile_look = tile;
      open_shown = true;
    }
    DrawShelfMenu(shelf, state, art, room, action);
    ImGui::PopID();
  }
  // ⚠ LA PLACE DE LA BANDE ENTIÈRE, réservée d'un bloc depuis son origine : les
  // onglets posés à la main n'ont pas dit au flux jusqu'où elle va.
  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(lying ? ImVec2(placed.band.length, thickness)
                     : ImVec2(thickness, placed.band.length));
  ImGui::PopStyleVar();
  // LE PONT DE L'ONGLET OUVERT : il mange le bord qui le sépare de ce qu'il
  // ouvre. ⚠ SANS LUI, L'OUVERT EST FERMÉ COMME LES AUTRES — son art ouvre un
  // bord, et ce qui suit repasse par-dessus.
  //
  // ⚠ LE BORD DÉPEND DE LA DISPOSITION : le BAS pour une rangée, la DROITE pour
  // une colonne — du côté de la table, toujours.
  //
  // ⚠ LE BORD ET L'ENCART SONT CEUX DE L'ART, donc à l'échelle ; le débord, lui,
  // franchit l'écart jusqu'à la table, qui ne grandit pas. Et le pont prend la
  // teinte de l'onglet qu'il prolonge : gris, il trancherait sur un onglet teint.
  if (open_shown) {
    const float border = ScaledPixels(kShelfBorderPixels, open_tile_look.scale);
    const float bridge_inset = ScaledPixels(kShelfBridgeInsetPixels, open_tile_look.scale);
    const ImU32 bridge =
        PaintedTint(MultiplyTint(kShelfBridgeColor, open_tile_look.look.open_tint));
    if (lying) {
      into->AddRectFilled(ImVec2(open_min.x + bridge_inset, open_max.y - border),
                          ImVec2(open_max.x - bridge_inset, open_max.y + kShelfBridgeOverlapPixels),
                          bridge);
    } else {
      into->AddRectFilled(ImVec2(open_max.x - border, open_min.y + bridge_inset),
                          ImVec2(open_max.x + kShelfBridgeOverlapPixels, open_max.y - bridge_inset),
                          bridge);
    }
  }
  if (!lying) {
    ImGui::EndChild();
    ImGui::PopStyleVar();
  }
}

}  // namespace

void DrawStorageShelfRow(StorageWindowState& state, const StorageWindowView& view,
                         const SkinArt& art, bool lying, float length,
                         StorageWindowAction& action) {
  DrawShelfRow(state, view, art, lying, length, action);
}

float StorageShelfThickness(const SkinArt& art, bool lying, const StorageShelfLook& look,
                            std::span<const StorageShelfView> shelves) {
  // Sans onglet, l'épaisseur que le réglage commun donnerait.
  if (shelves.empty()) {
    return AcrossOf(ShelfTileSize(art, lying, ShelfScale(look)), lying);
  }
  return ShelfTilesOf(art, lying, look, shelves).band.thickness;
}

ShelfBand PlaceShelfBand(std::span<const ImVec2> sizes, std::span<const float> scales, bool lying) {
  ShelfBand band;
  const std::size_t count = std::min(sizes.size(), scales.size());
  for (std::size_t rank = 0; rank < count; ++rank) {
    band.thickness = std::max(band.thickness, AcrossOf(sizes[rank], lying));
  }
  band.spots.reserve(count);
  float along = 0.0F;
  for (std::size_t rank = 0; rank < count; ++rank) {
    // ⚠ LES BORDS DE L'ART GROSSISSENT AVEC LUI : le recouvrement suit l'échelle,
    // sans quoi deux bords épais se poseraient côte à côte. Entre deux onglets
    // de tailles différentes, c'est celui du PLUS FIN des deux bords : le bord
    // épais reste entier.
    const float next_scale = rank + 1 < count ? scales[rank + 1] : scales[rank];
    const float overlap = ScaledPixels(kShelfTabOverlapPixels, std::min(scales[rank], next_scale));
    const float slack = band.thickness - AcrossOf(sizes[rank], lying);
    band.spots.push_back(
        ShelfSpot{.at = lying ? ImVec2(along, slack) : ImVec2(slack, along), .overlap = overlap});
    // ⚠ LE DERNIER NE RECOUVRE RIEN : la bande s'arrête à son bord.
    along += AlongOf(sizes[rank], lying) + (rank + 1 < count ? overlap : 0.0F);
  }
  band.length = along;
  return band;
}

StorageShelfLook ShelfLookOf(const StorageShelfLook& common, const StorageShelfOwnLook& own) {
  return StorageShelfLook{.open_tint = own.open_tint.value_or(common.open_tint),
                          .shut_tint = own.shut_tint.value_or(common.shut_tint),
                          .size_percent = std::clamp(own.size_percent.value_or(common.size_percent),
                                                     kShelfTabLeastPercent, kShelfTabMostPercent)};
}

}  // namespace ro::ui
