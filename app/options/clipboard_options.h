#pragma once

#include <vector>

#include "ro/ui/options_window.h"

#include "game/settings_file.h"
#include "options/voice_options.h"

namespace moonclient {

// ── L'HISTORIQUE DU PRESSE-PAPIERS, dans la section Interface ───────────────
//
// Une case, ÉTEINTE D'USINE : allumée, les dernières copies faites dans le
// client se retrouvent dans leur fenêtre. Voir `ClipboardHistory`.
inline constexpr int kClipboardRowBase = 9500;

enum class ClipboardRow : int {
  kRecording = 0,
  kCount,
};

static_assert(kVoiceRowBase + static_cast<int>(VoiceRow::kCount) <= kClipboardRowBase,
              "la plage du presse-papiers chevauche celle de la voix");

class ClipboardOptions {
 public:
  [[nodiscard]] bool recording() const noexcept { return recording_; }

  // ⚠ AVANT LA LECTURE DU FICHIER : la valeur présente ici est le défaut.
  void Declare(SettingsFile& into);

  // Ajoute ses lignes à celles d'une section.
  void ComposeInto(std::vector<ro::ui::OptionRowView>& rows) const;

  // Rend vrai quand la ligne était la sienne.
  [[nodiscard]] bool Change(const ro::ui::OptionsWindowAction& asked);

  // Le geste qu'envoie la fenêtre elle-même pour s'allumer ou s'éteindre : il
  // passe par le même chemin qu'un clic sur la case, et s'enregistre pareil.
  [[nodiscard]] static ro::ui::OptionsWindowAction RecordingAsked(bool on);

 private:
  bool recording_ = false;
};

}  // namespace moonclient
