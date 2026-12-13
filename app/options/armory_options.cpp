// L'armurerie dans la page du coffre. Voir l'en-tête.

#include "options/armory_options.h"

#include <cstddef>
#include <optional>

#include "ro/core/i18n.h"
#include "ro/ui/armory_look_model.h"

namespace moonclient {
namespace {

using ro::core::Tr;

// La clé du fichier. ⚠ GRAVÉE, et en anglais : la changer rend à tous les
// joueurs le réglage d'origine, sans que rien ne le dise.
constexpr const char* kStoreReplacedKey = "armory_store_replaced";

// LE CHOIX QU'UN RANG DU FICHIER NOMME, vide hors de l'énumération. Un rang
// négatif, converti, la dépasse aussi.
template <typename Choice>
[[nodiscard]] std::optional<Choice> ChoiceOf(int rank, std::size_t count) noexcept {
  if (static_cast<std::size_t>(rank) >= count) {
    return std::nullopt;
  }
  return static_cast<Choice>(rank);
}

template <typename Choice>
[[nodiscard]] int RankOf(Choice choice) noexcept {
  return static_cast<int>(choice);
}

template <typename Choice>
[[nodiscard]] int RankOf(std::optional<Choice> choice) noexcept {
  return choice.has_value() ? static_cast<int>(*choice) : kArmoryNoRank;
}

}  // namespace

void ArmoryOptions::Declare(SettingsFile& into) {
  into.Declare(kStoreReplacedKey, &store_replaced_);
  // ⚠ GRAVÉES comme la précédente.
  //
  // LA MÉMOIRE DE LA FENÊTRE, PAS DES RÉGLAGES DE LA PAGE : déclarées sous la
  // page « Storage », elles passent par son « Rétablir les défauts », mais la
  // fenêtre garde son onglet, ses tris et ses filtres, et `NoteWindow` les
  // réécrit à l'image suivante. Ce qui se rétablit est ce que la page montre.
  into.Declare("armory_tab", &remembered_.tab);
  into.Declare("armory_family", &remembered_.family);
  into.Declare("armory_equipment_only", &remembered_.equipment_only);
  into.Declare("armory_wearable_only", &remembered_.wearable_only);
  into.Declare("armory_outside_sets_only", &remembered_.outside_sets_only);
  into.Declare("armory_favorites_only", &remembered_.favorites_only);
  into.Declare("armory_group_alike", &remembered_.group_alike);
  into.Declare("armory_pieces_grid", &remembered_.pieces_grid);
  into.Declare("armory_pieces_detailed", &remembered_.pieces_detailed);
  into.Declare("armory_sets_wearable_only", &remembered_.sets_wearable_only);
  into.Declare("armory_legend_shown", &remembered_.legend_shown);
  into.Declare("armory_pieces_sort", &remembered_.pieces_sort);
  into.Declare("armory_pieces_descending", &remembered_.pieces_descending);
  into.Declare("armory_on_me_sort", &remembered_.on_me_sort);
  into.Declare("armory_on_me_descending", &remembered_.on_me_descending);
  into.Declare("armory_looks_ownership", &remembered_.looks_ownership);
  into.Declare("armory_looks_slot", &remembered_.looks_slot);
  into.Declare("armory_looks_sort", &remembered_.looks_sort);
}

ArmoryOptions::Remembered ArmoryOptions::Snapshot(const ro::ui::ArmoryWindowState& state) {
  return Remembered{.tab = RankOf(state.tab),
                    .family = RankOf(state.family),
                    .equipment_only = state.equipment_only,
                    .wearable_only = state.wearable_only,
                    .outside_sets_only = state.outside_sets_only,
                    .favorites_only = state.favorites_only,
                    .group_alike = state.group_alike,
                    .pieces_grid = state.pieces_grid,
                    .pieces_detailed = state.pieces_detailed,
                    .sets_wearable_only = state.sets_wearable_only,
                    .legend_shown = state.legend_shown,
                    .pieces_sort = RankOf(state.sort),
                    .pieces_descending = state.sort_descending,
                    .on_me_sort = RankOf(state.on_me_header.key),
                    .on_me_descending = state.on_me_header.descending,
                    .looks_ownership = RankOf(state.looks.ownership),
                    .looks_slot = RankOf(state.looks.slot),
                    .looks_sort = RankOf(state.looks.sort)};
}

void ArmoryOptions::Recall(ro::ui::ArmoryWindowState& state) const {
  using namespace ro::ui;
  const ArmoryWindowState fresh;
  state.tab = ChoiceOf<ArmoryTab>(remembered_.tab, kArmoryTabCount).value_or(fresh.tab);
  // L'ONGLET SE DEMANDE AUSSI : sans cela, la barre ouvrirait le premier.
  state.tab_request = state.tab;
  state.family = ChoiceOf<ArmoryFamily>(remembered_.family, kArmoryFamilyCount);
  // Une famille retenue l'emporte : les deux filtres sont exclusifs.
  state.equipment_only = !state.family.has_value() && remembered_.equipment_only;
  state.wearable_only = remembered_.wearable_only;
  state.outside_sets_only = remembered_.outside_sets_only;
  state.favorites_only = remembered_.favorites_only;
  state.group_alike = remembered_.group_alike;
  state.pieces_grid = remembered_.pieces_grid;
  state.pieces_detailed = remembered_.pieces_detailed;
  state.sets_wearable_only = remembered_.sets_wearable_only;
  state.legend_shown = remembered_.legend_shown;
  const std::optional<ArmorySort> pieces_sort =
      ChoiceOf<ArmorySort>(remembered_.pieces_sort, kArmorySortCount);
  state.sort = pieces_sort.value_or(fresh.sort);
  state.sort_descending = pieces_sort.has_value() && remembered_.pieces_descending;
  state.on_me_header.key = ChoiceOf<ArmorySort>(remembered_.on_me_sort, kArmorySortCount);
  state.on_me_header.descending =
      state.on_me_header.key.has_value() && remembered_.on_me_descending;
  state.looks.ownership =
      ChoiceOf<ArmoryLookOwnership>(remembered_.looks_ownership, kArmoryLookOwnershipCount)
          .value_or(fresh.looks.ownership);
  state.looks.slot = ChoiceOf<ArmoryLookSlot>(remembered_.looks_slot, kArmoryLookSlotCount);
  state.looks.sort = ChoiceOf<ArmoryLookSort>(remembered_.looks_sort, kArmoryLookSortCount)
                         .value_or(fresh.looks.sort);
}

bool ArmoryOptions::NoteWindow(const ro::ui::ArmoryWindowState& state) {
  const Remembered seen = Snapshot(state);
  if (seen == remembered_) {
    return false;
  }
  remembered_ = seen;
  return true;
}

void ArmoryOptions::ComposeInto(std::vector<ro::ui::OptionRowView>& rows) const {
  // Le bouton et la touche à lier sont les portes de la fenêtre : grisé quand
  // le serveur ne la sert pas, il dit pourquoi plutôt que de disparaître.
  //
  // ⚠ SON AIDE EST CELLE DE LA FENÊTRE : la puce de sa barre de titre mène à
  // cette page.
  rows.push_back(ro::ui::OptionRowView{
      .id = ArmoryRowId(ArmoryRow::kOpen),
      .label = Tr("Ouvrir l'armurerie"),
      .help = served_ ? Tr("Un storage d'équipement commun à TOUS les personnages de tous les "
                           "comptes de jeu de votre compte Moonlight. Seuls l'équipement et les "
                           "costumes y entrent, avec tout ce qu'ils portent : raffinement, cards, "
                           "options, grade.\n\nUne PIÈCE est rangée, sur moi — portée, ou dans "
                           "l'Inventory —, ou chez le personnage qui l'a sortie. Un SET est un nom "
                           "et des places, comme celles de la fenêtre d'équipement : une même "
                           "pièce peut servir plusieurs sets, et supprimer un set ne supprime "
                           "aucune pièce.\n\nRefusées : les locations, les pièces liées à un "
                           "personnage, à une guilde ou à un groupe, et ce que le storage refuse. "
                           "Le reste passe d'un compte de jeu à l'autre, même ce qui ne s'échange "
                           "pas.\n\n« Prendre » met dans "
                           "l'Inventory ; « Prendre et porter » habille le personnage du set, et "
                           "ce qu'il ne peut pas porter reste de côté ; « Ranger » rend à "
                           "l'armurerie ce que le personnage en a, porté ou dans l'Inventory. Une "
                           "pièce entre en la glissant depuis l'Inventory, ou par clic droit puis "
                           "« Vers l'armurerie ». Alt + clic droit dans l'Inventory l'y range "
                           "aussi, quand l'armurerie est ouverte et que ni le storage ni le "
                           "chariot ne le sont ; dans l'armurerie, Alt + clic droit reprend une "
                           "pièce rangée. « Ranger l'équipement non porté » laisse les "
                           "pièces favorites dans l'Inventory : elles se rangent à la main.\n\nUn "
                           "seul compte de jeu tient l'armurerie à la fois. Elle s'ouvre aussi par "
                           "/armurerie et par son icône du menu ; la touche se règle dans la "
                           "configuration des raccourcis, sous « Armurerie ».")
              : rules_received_ ? Tr("Ce serveur ne sert pas l'armurerie.")
                                : Tr("Les règles du serveur ne sont pas encore arrivées : "
                                     "réessayez dans un instant."),
      .kind = ro::ui::OptionKind::kAction,
      .object = open_key_.empty() ? Tr("Aucune touche") : open_key_.c_str()});
  rows.back().heading = Tr("Armurerie");
  rows.back().disabled = !served_;
  rows.push_back(ro::ui::OptionRowView{
      .id = ArmoryRowId(ArmoryRow::kStoreReplaced),
      .label = Tr("Ranger ce que je retire"),
      .help = Tr("Quand un set se porte, les pièces qu'il remplace repartent à l'armurerie "
                 "plutôt que dans l'Inventory. C'est la valeur de la case de la fiche d'un "
                 "set à chaque entrée en jeu."),
      .kind = ro::ui::OptionKind::kToggle,
      .on = store_replaced_});
}

bool ArmoryOptions::Change(const ro::ui::OptionsWindowAction& asked) {
  if (asked.changed < kArmoryRowBase ||
      asked.changed >= kArmoryRowBase + static_cast<int>(ArmoryRow::kCount)) {
    return false;
  }
  if (asked.changed == ArmoryRowId(ArmoryRow::kStoreReplaced)) {
    store_replaced_ = asked.on;
  }
  return true;
}

}  // namespace moonclient
