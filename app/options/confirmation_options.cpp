// Les questions avant un geste sans retour. Voir l'en-tête.

#include "options/confirmation_options.h"

#include "ro/core/i18n.h"

namespace moonclient {
namespace {

using ro::core::Tr;

// La clé du fichier. ⚠ GRAVÉE, et en anglais : la changer rend à tous les
// joueurs le réglage d'origine, sans que rien ne le dise.
constexpr const char* kMemorialDestroyKey = "memorial_destroy_confirm";

}  // namespace

void ConfirmationOptions::Declare(SettingsFile& into) {
  into.Declare(kMemorialDestroyKey, &memorial_destroy_asked_);
}

void ConfirmationOptions::ComposeInto(std::vector<ro::ui::OptionRowView>& rows) const {
  rows.push_back(ro::ui::OptionRowView{
      .id = ConfirmationRowId(ConfirmationRow::kMemorialDestroy),
      .label = Tr("Confirmer la destruction d'une instance"),
      .help = Tr("Une question précède la destruction d'une instance. Décoche pour que le "
                 "bouton la détruise dès le clic."),
      .kind = ro::ui::OptionKind::kToggle,
      .on = memorial_destroy_asked_});
  rows.back().heading = Tr("Confirmations");
}

bool ConfirmationOptions::Change(const ro::ui::OptionsWindowAction& asked) {
  if (asked.changed != ConfirmationRowId(ConfirmationRow::kMemorialDestroy)) {
    return false;
  }
  memorial_destroy_asked_ = asked.on;
  return true;
}

}  // namespace moonclient
