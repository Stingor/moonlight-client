// L'historique du presse-papiers. Voir l'en-tête.

#include "options/clipboard_options.h"

#include <algorithm>
#include <cmath>

#include "ro/core/i18n.h"

namespace moonclient {
namespace {

// Les clés du fichier. ⚠ GRAVÉES : en changer rend à tous les joueurs le réglage
// d'origine, sans que rien ne le dise.
constexpr const char* kRecordingKey = "clipboard_history";
constexpr const char* kSavedKey = "clipboard_history_saved";
constexpr const char* kCapacityKey = "clipboard_history_size";

constexpr int kRecordingRowId = kClipboardRowBase + static_cast<int>(ClipboardRow::kRecording);
constexpr int kSavedRowId = kClipboardRowBase + static_cast<int>(ClipboardRow::kSaved);
constexpr int kCapacityRowId = kClipboardRowBase + static_cast<int>(ClipboardRow::kCapacity);

constexpr int kLeastCapacity = static_cast<int>(kClipboardHistoryLeastCapacity);
constexpr int kMostCapacity = static_cast<int>(kClipboardHistoryMostCapacity);

}  // namespace

std::size_t ClipboardOptions::capacity() const noexcept {
  return static_cast<std::size_t>(std::clamp(capacity_, kLeastCapacity, kMostCapacity));
}

void ClipboardOptions::Declare(SettingsFile& into) {
  // L'HISTORIQUE TIENT À LA MACHINE, comme son fichier : il ne suit aucun
  // personnage. Changer de profil ne l'éteint donc pas — l'éteindre l'oublie.
  const SettingsFile::MachineScope machine(into);
  into.Declare(kRecordingKey, &recording_);
  into.Declare(kSavedKey, &saved_);
  into.Declare(kCapacityKey, &capacity_);
}

void ClipboardOptions::ComposeInto(std::vector<ro::ui::OptionRowView>& rows) const {
  rows.push_back(ro::ui::OptionRowView{
      .id = kRecordingRowId,
      .label = ro::core::Tr("Historique du presse-papiers"),
      .help = ro::core::Tr("Garde les dernières copies faites dans le client — noms, liens "
                           "d'items, positions, captures — pour les reprendre dans leur fenêtre "
                           "(Ctrl+Maj+V par défaut). Éteindre l'historique l'oublie, et efface "
                           "ce qui en était gardé sur le disque."),
      .kind = ro::ui::OptionKind::kToggle,
      .on = recording_});
  rows.back().heading = ro::core::Tr("Presse-papiers");
  rows.push_back(ro::ui::OptionRowView{
      .id = kCapacityRowId,
      .label = ro::core::Tr("Copies retenues"),
      .help = ro::core::Tr("Combien de copies la fenêtre garde. Les épinglées comptent dans le "
                           "nombre, mais partent en dernier."),
      .kind = ro::ui::OptionKind::kSlider,
      .value = static_cast<float>(capacity()),
      .lowest = static_cast<float>(kLeastCapacity),
      .highest = static_cast<float>(kMostCapacity),
      .format = "%.0f"});
  rows.back().indented = true;
  rows.back().disabled = !recording_;
  rows.push_back(ro::ui::OptionRowView{
      .id = kSavedRowId,
      .label = ro::core::Tr("Garder d'une session à l'autre"),
      .help = ro::core::Tr("Écrit l'historique dans savedata/clipboard_history.yml pour le "
                           "retrouver au prochain lancement, épingles comprises. Les textes "
                           "seulement : une capture ou un GIF reste en mémoire."),
      .help_warning = ro::core::Tr("Le fichier garde en clair ce que vous avez copié, "
                                   "chuchotements compris. Éteindre cette case l'efface."),
      .kind = ro::ui::OptionKind::kToggle,
      .on = saved_});
  rows.back().indented = true;
  rows.back().disabled = !recording_;
}

bool ClipboardOptions::Change(const ro::ui::OptionsWindowAction& asked) {
  if (asked.changed == kRecordingRowId) {
    recording_ = asked.on;
    return true;
  }
  if (asked.changed == kSavedRowId) {
    saved_ = asked.on;
    return true;
  }
  if (asked.changed == kCapacityRowId) {
    capacity_ =
        std::clamp(static_cast<int>(std::lround(asked.value)), kLeastCapacity, kMostCapacity);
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
