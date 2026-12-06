#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "ro/render/title_table.h"
#include "ro/vfs/achievement_catalog.h"

namespace moonclient {

// LES PALIERS DE LA COLLECTION DE LOOKS : des succès du serveur, comme ceux de
// l'album de cards. Leurs seuils, leurs noms, leurs scores et leurs titres se
// lisent dans la base des succès (`data\yaml_files\achievements.yml`), jamais
// ici : le serveur les écrit, et le client les montre tels qu'il les trouve.

// LES SUCCÈS DU GROUPE DES LOOKS, par numéro : les dix paliers, de 1 à 2 500
// looks. Un numéro que la base ne connaît pas ne fait simplement pas de palier.
inline constexpr std::array<std::uint32_t, 10> kArmoryLookAchievementIdList = {
    900020, 900021, 900022, 900023, 900024, 900025, 900026, 900027, 900028, 900029};
inline constexpr std::span<const std::uint32_t> kArmoryLookAchievementIds{
    kArmoryLookAchievementIdList};

// UN PALIER, prêt à montrer.
struct ArmoryLookTier {
  // Les looks acquis qui l'atteignent : le but du premier objectif du succès.
  int threshold = 0;
  std::string name;
  // Son score s'il en a un, et le titre qu'il donne s'il en donne un ; vide
  // s'il ne rapporte rien.
  std::string reward;
};

// LES PALIERS DE CES SUCCÈS, dans leur ordre. Un succès que la base ne connaît
// pas, ou dont le premier objectif n'a pas de but, n'en fait pas : un palier
// sans seuil ne se placerait nulle part. Sans base, aucun.
[[nodiscard]] std::vector<ArmoryLookTier> ArmoryLookTiersOf(
    const ro::vfs::AchievementCatalog* achievements, const ro::render::TitleTable* titles,
    std::span<const std::uint32_t> achievement_ids);

}  // namespace moonclient
