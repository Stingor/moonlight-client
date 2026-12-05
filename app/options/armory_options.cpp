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
  rows.push_back(ro::ui::OptionRowView{
      .id = ArmoryRowId(ArmoryRow::kOpen),
      .label = Tr("Ouvrir l'armurerie"),
      .help = served_ ? Tr("Un storage d'équipement commun à tous les personnages de votre "
                           "compte Moonlight. La touche se règle dans la configuration des "
                           "raccourcis, sous « Armurerie ».")
                      : Tr("Ce serveur ne sert pas l'armurerie."),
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
