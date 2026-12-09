#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ro/core/error.h"
#include "ro/vfs/vfs.h"

namespace ro::vfs {

// LE GESTE QU'UNE CRÉATURE FAIT pour une compétence.
//
// Une créature ou un PNJ n'a pas de posture d'emploi par état, comme un joueur :
// c'est cette table qui dit son geste, et une compétence qu'elle ne nomme pas
// n'en donne AUCUN.

// La table, que `scripts/yaml_tables/install_text_tables.py` tire de
// `data\monsterskillinfo.xml` de l'installation :
//
//     version: 1
//     monsters:
//       bigfoot:
//         179: {action: 7}
//       high_orc:
//         195: {action: 6, loop_type: 1}
//
// La conversion ne garde que ce qu'une recherche du client atteint : le premier
// bloc d'une espèce, la première entrée d'une compétence, et seulement si elle
// porte une action.
inline constexpr std::string_view kMonsterSkillActionsPath =
    "data\\yaml_files\\monster_skill_actions.yml";

struct MonsterSkillAction {
  // Le numéro d'action du sprite, compté à partir de UN.
  std::int32_t action = 0;
  // Zéro joue l'action UNE fois, puis rend l'acteur à l'attente ; toute autre
  // valeur la fait tourner jusqu'au geste suivant.
  std::int32_t loop_type = 0;
};

class MonsterSkillActionTable {
 public:
  // Le texte de `monster_skill_actions.yml`. Refuse un texte qui n'est pas du
  // YAML, dont `version` n'est pas 1, sans table `monsters` ou vide, dont une
  // espèce n'est pas écrite en minuscules, dont une entrée n'est pas une table,
  // manque d'action ou porte un champ inconnu.
  [[nodiscard]] static core::Result<MonsterSkillActionTable> Parse(std::string_view yaml_text);

  // Le geste de cette espèce pour cette compétence, ou rien. Le nom se compare
  // en MINUSCULES, comme le client l'abaisse avant de chercher.
  [[nodiscard]] std::optional<MonsterSkillAction> Find(std::string_view resource_name,
                                                       std::uint32_t skill_id) const;

  [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }

 private:
  struct Entry {
    std::string resource_name;
    std::uint32_t skill_id = 0;
    MonsterSkillAction gesture;
  };
  // Triées par espèce puis par compétence.
  std::vector<Entry> entries_;
};

// Lit la table. ABSENTE, c'est une erreur `kNotFound` : l'appelant décide s'il
// s'en passe.
[[nodiscard]] core::Result<MonsterSkillActionTable> ReadMonsterSkillActions(Vfs& vfs);

}  // namespace ro::vfs
