#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "ro/core/error.h"
#include "ro/vfs/vfs.h"

namespace ro::vfs {

// LA TRACE QUE CHACUN LAISSE DANS LA NEIGE. Une image ne la dit pas : un fantôme peint
// son bas au ras du sol sans le toucher, un serpent rampe, un Poring rebondit. Deux
// tables la donnent :
//
//   * `data\yaml_files\footprints.yml`, éditée À LA MAIN : les joueurs, les montures,
//     les PNJ, et des exceptions par sprite ou par monstre ;
//   * `data\yaml_files\footprint_monsters.yml`, calculée pour chaque monstre depuis sa
//     race, sa taille et son sprite : voir `scripts/yaml_tables/footprint_monsters.py`.
inline constexpr std::string_view kFootprintPath = "data\\yaml_files\\footprints.yml";
inline constexpr std::string_view kMonsterFootprintPath =
    "data\\yaml_files\\footprint_monsters.yml";

// L'ALLURE : ce qui se marque, et comment.
enum class Gait : std::uint8_t {
  // Deux pieds, l'un après l'autre.
  kFeet,
  // Quatre pattes.
  kPaws,
  // De petites pattes, des deux côtés.
  kLegs,
  // Une marque ronde à chaque bond.
  kHop,
  // Une traînée continue.
  kTrail,
  // Rien : il vole.
  kNone,
};

struct Footprint {
  Gait gait = Gait::kFeet;
  // Un : le pas d'un High Wizard.
  float size = 1.0F;

  [[nodiscard]] bool operator==(const Footprint&) const = default;
};

class FootprintTable {
 public:
  // Lit les deux tables. L'une ou l'autre absente n'est pas une faute ; `refused` reçoit
  // ce qu'une table présente a de mal formé, que l'autre ne paie pas.
  [[nodiscard]] static FootprintTable Load(Vfs& vfs, std::string* refused = nullptr);

  // Ajoute le texte de la table éditée, ou celui de la table calculée. Un texte refusé
  // ne change rien.
  [[nodiscard]] core::Result<void> ReadEdited(std::string_view yaml_text);
  [[nodiscard]] core::Result<void> ReadMonsters(std::string_view yaml_text);

  // `player` : cette classe est un métier de joueur. Une classe que la table calculée
  // ne connaît pas comme monstre est un PNJ : `jobs` la nomme aussi.
  [[nodiscard]] Footprint Of(std::uint32_t job, bool player) const;

 private:
  // Ce qu'une ligne dit ; le reste vient d'au-dessus.
  struct Line {
    std::optional<Gait> gait;
    std::optional<float> size;
    [[nodiscard]] Footprint Over(const Footprint& under) const {
      return {.gait = gait.value_or(under.gait), .size = size.value_or(under.size)};
    }
  };
  struct Monster {
    std::string sprite;
    Footprint print;
  };
  friend struct FootprintReader;

  Line players_;
  Line npcs_;
  std::map<std::uint32_t, Line> jobs_;
  std::map<std::string, Line, std::less<>> sprites_;
  std::map<std::uint32_t, Line> overrides_;
  std::map<std::uint32_t, Monster> monsters_;
};

}  // namespace ro::vfs
