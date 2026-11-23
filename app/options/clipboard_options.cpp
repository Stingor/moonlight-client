// L'historique du presse-papiers. Voir l'en-tête.

#include "options/clipboard_options.h"

#include "ro/core/i18n.h"

namespace moonclient {
namespace {

// La clé du fichier. ⚠ GRAVÉE : en changer rend à tous les joueurs le réglage
// d'origine, sans que rien ne le dise.
constexpr const char* kRecordingKey = "clipboard_history";

constexpr int kRecordingRowId = kClipboardRowBase + static_cast<int>(ClipboardRow::kRecording);

}  // namespace

void ClipboardOptions::Declare(SettingsFile& into) { into.Declare(kRecordingKey, &recording_); }

void ClipboardOptions::ComposeInto(std::vector<ro::ui::OptionRowView>& rows) const {
  rows.push_back(ro::ui::OptionRowView{
      .id = kRecordingRowId,
      .label = ro::core::Tr("Historique du presse-papiers"),
      .help = ro::core::Tr("Garde les vingt dernières copies faites dans le client — noms, liens "
                           "d'items, positions, captures — pour les reprendre dans leur fenêtre "
                           "(Ctrl+Maj+V par défaut). En mémoire seulement : rien n'est écrit sur "
                           "le disque, et éteindre l'historique l'oublie."),
      .kind = ro::ui::OptionKind::kToggle,
      .on = recording_});
  rows.back().heading = ro::core::Tr("Presse-papiers");
}

bool ClipboardOptions::Change(const ro::ui::OptionsWindowAction& asked) {
  if (asked.changed == kRecordingRowId) {
    recording_ = asked.on;
    return true;
  }
  return false;
}

ro::ui::OptionsWindowAction ClipboardOptions::RecordingAsked(bool on) {
  ro::ui::OptionsWindowAction asked;
  asked.changed = kRecordingRowId;
  asked.on = on;
  return asked;
}

}  // namespace moonclient
