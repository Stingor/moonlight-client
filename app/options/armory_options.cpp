// L'armurerie dans la page du coffre. Voir l'en-tête.

#include "options/armory_options.h"

#include "ro/core/i18n.h"

namespace moonclient {
namespace {

using ro::core::Tr;

// La clé du fichier. ⚠ GRAVÉE, et en anglais : la changer rend à tous les
// joueurs le réglage d'origine, sans que rien ne le dise.
constexpr const char* kStoreReplacedKey = "armory_store_replaced";

}  // namespace

void ArmoryOptions::Declare(SettingsFile& into) {
  into.Declare(kStoreReplacedKey, &store_replaced_);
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
                           "« Vers l'armurerie ». « Ranger l'équipement non porté » laisse les "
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
