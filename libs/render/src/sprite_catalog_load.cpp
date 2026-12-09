// Le CHARGEMENT du catalogue : lire les tables, et n'en garder que ce qui sert
// à habiller un acteur.
//
// Séparé de la construction des chemins, qui n'a besoin que du catalogue déjà
// lu : l'une parle au VFS, l'autre assemble des chaînes.

#include <utility>

#include "ro/core/log.h"
#include "ro/render/sprite_catalog.h"
#include "ro/vfs/monster_skill_actions.h"

namespace ro::render {

core::Result<SpriteCatalog> LoadSpriteCatalog(vfs::Vfs& vfs) {
  SpriteCatalog catalog;
  auto tables = ReadSpriteTables(vfs);
  if (!tables) {
    return std::unexpected(tables.error());
  }
  catalog.tables = std::move(*tables);

  // La table des objets se lit À PART — voir `ro/vfs/item_table.h`. Ses
  // dizaines de milliers d'entrées n'ont rien à faire parmi les tables de
  // sprites.
  auto items = vfs::ReadItemTable(vfs);
  if (!items) {
    return std::unexpected(items.error());
  }
  catalog.items = std::move(*items);

  // Les gestes de créature : une table absente laisse le catalogue sans geste,
  // comme le client sans son fichier. Une table illisible aussi, en le disant :
  // les créatures ne bougent plus en employant une compétence, mais tout le
  // reste se dessine.
  if (auto gestures = vfs::ReadMonsterSkillActions(vfs); gestures) {
    catalog.monster_skill_actions = std::move(*gestures);
  } else if (gestures.error().code != core::ErrorCode::kNotFound) {
    core::LogWarning(
        "gestes de créature : {} — aucune créature ne bougera en employant une "
        "compétence",
        core::Describe(gestures.error()));
  }
  return catalog;
}

}  // namespace ro::render
