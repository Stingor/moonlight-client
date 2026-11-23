#pragma once

#include <cstddef>
#include <vector>

#include "ro/ui/options_window.h"

#include "capture/clipboard_history.h"
#include "game/settings_file.h"
#include "options/voice_options.h"

namespace moonclient {

// ── L'HISTORIQUE DU PRESSE-PAPIERS, dans la section Interface ───────────────
//
// Une case, ÉTEINTE D'USINE : allumée, les dernières copies faites dans le
// client se retrouvent dans leur fenêtre. Voir `ClipboardHistory`. Sous elle,
// combien de copies elle retient, et si elles se gardent d'une session à
// l'autre — éteint d'usine aussi, puisque le fichier porte ce qui a été copié.
inline constexpr int kClipboardRowBase = 9500;

enum class ClipboardRow : int {
  kRecording = 0,
  kSaved,
  kCapacity,
  kCount,
};

static_assert(kVoiceRowBase + static_cast<int>(VoiceRow::kCount) <= kClipboardRowBase,
              "la plage du presse-papiers chevauche celle de la voix");

class ClipboardOptions {
 public:
  [[nodiscard]] bool recording() const noexcept { return recording_; }
  [[nodiscard]] bool saved() const noexcept { return saved_; }
  // Ramenée entre les bornes de l'historique : le fichier de réglages se
  // retouche à la main.
  [[nodiscard]] std::size_t capacity() const noexcept;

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
  bool saved_ = false;
  int capacity_ = static_cast<int>(kClipboardHistoryCapacity);
};

}  // namespace moonclient
