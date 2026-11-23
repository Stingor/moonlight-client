#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "ro/core/i18n.h"
#include "ro/ui/skin_art.h"

namespace ro::ui {

// L'HISTORIQUE DU PRESSE-PAPIERS : les dernières copies faites DANS LE CLIENT,
// pour en reprendre une sans refaire le geste qui l'a produite.
//
// ⚠ CETTE FENÊTRE NE TIENT PAS L'HISTORIQUE : elle en reçoit une vue, et rend
// ce que le joueur demande. C'est `app` qui note, oublie et recopie.

inline constexpr const char* kClipboardWindowTitle = core::TrText("Presse-papiers");
inline constexpr const char* kClipboardWindowId = "presse_papiers";

// Le filtre, terminaison comprise.
inline constexpr std::size_t kClipboardFilterSize = 64;

// Les rangs que les touches 1 à 9 reprennent, fenêtre au premier plan.
inline constexpr std::size_t kClipboardDigitShortcuts = 9;

// CE QU'UNE COPIE PORTE, reconnu à son contenu : c'est ce qui donne à chaque
// ligne sa pastille et son aperçu lisible.
enum class ClipKind : std::uint8_t {
  kText,
  // Plusieurs lignes : un extrait du journal, de la conversation.
  kLines,
  kNumber,
  // Trois nombres : une position, une rotation, une échelle.
  kTriple,
  kWebAddress,
  // Une balise d'item, en clair ou encodée.
  kItem,
  // Une balise de navigation : un lieu, un PNJ, un monstre à chercher.
  kPlace,
  kAnimation,
  kPicture,
};

// Le genre d'un texte copié. Une balise l'emporte sur la forme : un lien
// d'objet sur plusieurs lignes reste un objet.
[[nodiscard]] ClipKind ClassifyClip(std::string_view text);

// L'APERÇU D'UNE LIGNE : le texte que le joueur LIT, et non celui qui voyage.
// Les balises tombent avec leur charge — `<INFO>…</INFO>` —, les blancs se
// resserrent, et seule la première ligne reste.
[[nodiscard]] std::string ClipPreview(std::string_view text);

// L'ÂGE D'UNE COPIE, tel qu'on le dit : « à l'instant », « 3 min », « 2 h ».
[[nodiscard]] std::string ClipAgeText(std::uint32_t age_s);

// Une ligne de l'historique, recopiée pour l'image.
struct ClipEntryView {
  // L'identité de la copie : elle survit aux copies suivantes, pas le rang.
  std::uint32_t serial = 0;
  ClipKind kind = ClipKind::kText;
  // Vide pour une image : c'est `detail` qui la décrit.
  std::string_view text;
  // « 320 × 240 · 48 images » ; vide pour un texte.
  std::string_view detail;
  std::uint32_t age_s = 0;
  // Combien de fois la même copie est revenue d'affilée.
  std::uint32_t repeats = 1;
  bool pinned = false;
  // C'est ce que le presse-papiers porte en ce moment.
  bool current = false;
  // Faux pour une image dont le contenu a été libéré : elle reste lisible,
  // elle ne se recopie plus.
  bool available = true;
  // LA VIGNETTE d'une image, déjà téléversée par `app` ; zéro sans vignette.
  std::uint64_t thumbnail_texture = 0;
  float thumbnail_width_px = 0.0F;
  float thumbnail_height_px = 0.0F;
};

struct ClipboardWindowView {
  // L'option du jeu : éteinte, rien ne se note, et la fenêtre propose de
  // l'allumer.
  bool recording = false;
  // La plus récente d'abord.
  std::span<const ClipEntryView> entries;
  std::size_t capacity = 0;
  // Une conversation est là pour recevoir un collage.
  bool chat_available = false;
};

struct ClipboardWindowState {
  bool open = false;
  // Au premier plan à la prochaine image : la touche qui l'ouvre la montre.
  bool raise = false;
  std::array<char, kClipboardFilterSize> filter = {};
};

enum class ClipVerb : std::uint8_t {
  kNothing,
  kCopy,
  kPasteInChat,
  kTogglePin,
  kForget,
  kForgetAll,
  kStartRecording,
  kStopRecording,
};

struct ClipboardWindowAsk {
  ClipVerb verb = ClipVerb::kNothing;
  std::uint32_t serial = 0;
};

// Les lignes que le filtre retient, par rang dans `entries`. La casse est
// ignorée sur l'ASCII, comme partout ailleurs.
[[nodiscard]] bool ClipMatchesFilter(const ClipEntryView& entry, std::string_view filter);

[[nodiscard]] ClipboardWindowAsk DrawClipboardWindow(const ClipboardWindowView& view,
                                                     ClipboardWindowState& state,
                                                     const SkinArt& art);

}  // namespace ro::ui
