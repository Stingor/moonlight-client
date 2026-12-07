#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "ro/sim/armory.h"
#include "ro/ui/armory_window.h"
#include "ro/vfs/job_names.h"

#include "items/armory_mannequins.h"

namespace moonclient {

// LES SETS DE L'ARMURERIE, TELS QUE LA FENÊTRE LES MONTRE : composés depuis
// l'état de `sim`.
//
// ⚠ L'ÉTAT D'UNE PLACE NE SE COMPOSE PAS ICI : la fenêtre le lit sur la pièce
// que la place désigne, dans la vue des pièces.

// L'ÉTAGE DE LA FENÊTRE, depuis celui du fil.
[[nodiscard]] ro::ui::ArmoryLayer ArmoryLayerOf(ro::sim::ArmorySetLayer layer) noexcept;
// Et dans l'autre sens.
[[nodiscard]] ro::sim::ArmorySetLayer ArmorySetLayerOf(ro::ui::ArmoryLayer layer) noexcept;

// LE PERSONNAGE CONNECTÉ PEUT-IL PORTER CE SET ? Oui quand chaque pièce que la
// liste connaît est portable ici. ⚠ UNE PIÈCE NON IDENTIFIÉE NE COMPTE PAS : le
// serveur ne la dit jamais portable, et ne l'habille jamais. Une pièce
// disparue non plus.
[[nodiscard]] bool ArmorySetWearableHere(const ro::sim::ArmorySet& set,
                                         const ro::sim::Armory& armory);

// LE JOB DU PERSONNAGE CONNECTÉ, depuis le corps que le serveur montre : à
// pied pour un corps monté ; aucun sous un costume, qui ne dit plus rien du
// job — tous les sets se montrent alors.
[[nodiscard]] std::optional<std::uint16_t> ArmoryCharacterJob(std::uint16_t shown_job) noexcept;

class ArmorySetViews {
 public:
  // Recompose les vues quand l'une de leurs sources a changé : les listes, les
  // commandes en vol, les sets qu'un dépôt vers une place attend, ou la table
  // des jobs. Vrai si elles ont été refaites.
  //
  // `awaited` : LES SETS QU'UN ENCHAÎNEMENT ATTEND, triés. Ils se disent en
  // attente comme sous une commande de set en vol : un geste sur l'une de
  // leurs places, pendant le dépôt, serait écrasé par la place qui suit.
  //
  // `character_job` : LE JOB DU PERSONNAGE CONNECTÉ. Un set est dit de son job
  // (`ArmorySetView::job_here`) quand il est fait pour ce numéro de job
  // exactement, ou pour aucun ; sans job connu, tous le sont.
  bool Refresh(const ro::sim::Armory& armory, const ro::vfs::JobNames* jobs,
               std::span<const std::uint16_t> awaited = {},
               std::optional<std::uint16_t> character_job = std::nullopt);

  // ⚠ DES VUES SUR CETTE COMPOSITION : elles valent jusqu'au prochain
  // `Refresh` qui recompose.
  [[nodiscard]] std::span<const ro::ui::ArmorySetView> sets() const noexcept { return views_; }

  // CHANGE À CHAQUE COMPOSITION : la grille des sets se refait avec elle.
  [[nodiscard]] std::uint32_t revision() const noexcept { return revision_; }

  // Oublie tout : la prochaine composition se fera.
  void Forget() noexcept { composed_ = false; }

  // POSE SUR CHAQUE SET L'IMAGE QUE LE CACHE TIENT, vide tant qu'il n'a pas été
  // peint, et l'effet de chapeau que son peintre fait vivre. Un set dont les
  // pièces allument un effet (`ArmorySetEffects`) réduit son mannequin pour
  // lui faire place, peintre venu ou non — et dès sa première image, posé ou
  // non avant. ⚠ APRÈS CHAQUE `Refresh` : une composition refaite les vide.
  void Dress(const ArmoryMannequins& mannequins, const ArmoryLookEffects& effects,
             const ro::sim::Armory& armory, const ro::sim::HatEffectItems* hat_effects);

 private:
  struct Sources {
    std::uint32_t lists = 0;
    std::uint32_t orders = 0;
    const ro::vfs::JobNames* jobs = nullptr;
    std::vector<std::uint16_t> awaited;
    std::optional<std::uint16_t> character_job;
    bool operator==(const Sources&) const = default;
  };

  std::vector<ro::ui::ArmorySetView> views_;
  // LES TEXTES ET LES PLACES QUE LES VUES REGARDENT, écrits en entier avant
  // qu'aucune vue ne s'y pose.
  std::vector<std::string> names_;
  std::vector<std::string> jobs_;
  std::vector<ro::ui::ArmorySetPlaceView> places_;
  Sources sources_;
  std::uint32_t revision_ = 0;
  bool composed_ = false;
};

}  // namespace moonclient
