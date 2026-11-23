#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ro/formats/image.h"
#include "ro/ui/clipboard_window.h"

namespace moonclient {

// L'HISTORIQUE DU PRESSE-PAPIERS : les dernières copies faites dans le client.
//
// 🔴 EN MÉMOIRE, ET ÉTEINT D'USINE. Une copie porte un chuchotement, un nom,
// une adresse : rien n'en va sur le disque sans que le joueur l'ait demandé
// (voir `clipboard_history_file.h`), et éteindre l'historique l'oublie
// aussitôt, épingles comprises.
//
// ⚠ CE QUI EST NOTÉ EST CE QUI EST PARTI, pas ce qui a été demandé : le texte
// tel qu'ImGui l'a remis au système, l'animation telle que le presse-papiers
// l'a acceptée.

// LES COPIES RETENUES, épingles comprises : le réglage d'usine, et les bornes
// que le réglage du joueur respecte.
inline constexpr std::size_t kClipboardHistoryCapacity = 20;
inline constexpr std::size_t kClipboardHistoryLeastCapacity = 10;
inline constexpr std::size_t kClipboardHistoryMostCapacity = 100;

// UNE COPIE DE TEXTE GARDÉE D'UNE SESSION À L'AUTRE : les images n'en sont
// pas, elles restent en mémoire.
struct SavedClip {
  std::string text;
  bool pinned = false;
  // Depuis combien de temps elle a été copiée.
  std::uint64_t age_ms = 0;

  friend bool operator==(const SavedClip&, const SavedClip&) = default;
};

// CE QUE LES IMAGES PEUVENT PESER ENSEMBLE. Une capture d'écran entier pèse
// huit mégaoctets en RGBA ; au-delà, la plus ancienne non épinglée lâche son
// contenu et garde sa vignette.
inline constexpr std::size_t kClipboardImageBudgetBytes = 128U * 1024U * 1024U;

// Le plus grand côté d'une vignette, en pixels.
inline constexpr int kClipboardThumbnailLongestPx = 160;

struct ClipboardEntry {
  std::uint32_t serial = 0;
  ro::ui::ClipKind kind = ro::ui::ClipKind::kText;
  // Le texte copié ; vide pour une image.
  std::string text;
  // Ce qui décrit une image : « 320 × 240 · 48 images ».
  std::string detail;
  std::uint64_t noted_ms = 0;
  std::uint32_t repeats = 1;
  bool pinned = false;
  // LE CONTENU D'UNE IMAGE, pour la recopier : les octets du GIF, ou l'image
  // fixe. Vidés quand le budget les reprend.
  std::vector<std::uint8_t> animation;
  ro::formats::Image picture;
  ro::formats::Image thumbnail;

  [[nodiscard]] bool available() const noexcept {
    return !text.empty() || !animation.empty() || !picture.empty();
  }
  [[nodiscard]] std::size_t payload_bytes() const noexcept {
    return animation.size() + picture.pixels.size();
  }
};

// Une image réduite pour tenir dans `longest_px`, par moyenne des pixels
// qu'elle recouvre. L'image vide reste vide.
[[nodiscard]] ro::formats::Image ShrinkForThumbnail(const ro::formats::Image& image,
                                                    int longest_px);

class ClipboardHistory {
 public:
  // Allumer ne rend rien ; éteindre oublie tout.
  void SetRecording(bool recording);
  [[nodiscard]] bool recording() const noexcept { return recording_; }

  // Ramenée entre ses bornes. Plus basse, elle retire aussitôt l'excédent, les
  // plus anciennes non épinglées d'abord.
  void SetCapacity(std::size_t capacity);
  [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }

  // ── D'UNE SESSION À L'AUTRE ────────────────────────────────────────────────
  // Reprend des copies gardées, la plus récente d'abord, DERRIÈRE celles de la
  // session : une copie déjà présente n'est pas doublée, et aucune ne devient
  // « en cours ». Sans effet éteint.
  void Restore(std::span<const SavedClip> saved, std::uint64_t now_ms);
  // Ce qui se garde : les textes, la plus récente d'abord.
  [[nodiscard]] std::vector<SavedClip> Saved(std::uint64_t now_ms) const;

  // ── CE QUI SE NOTE ─────────────────────────────────────────────────────────
  // Sans effet éteint, ou pour un texte vide.
  //
  // ⚠ UNE COPIE DÉJÀ PRÉSENTE REMONTE EN TÊTE au lieu de se dédoubler : c'est
  // ce que fait « recopier », et ce qu'on attend d'un nom copié deux fois. Elle
  // garde son épingle ; collée à la tête, elle compte une répétition.
  void NoteText(std::string_view text, std::uint64_t now_ms);
  void NoteAnimation(std::vector<std::uint8_t> gif, const ro::formats::Image& first_frame,
                     std::size_t frame_count, std::uint64_t now_ms);
  void NotePicture(ro::formats::Image picture, std::uint64_t now_ms);

  // ── CE QUE LE JOUEUR DEMANDE ───────────────────────────────────────────────
  [[nodiscard]] const ClipboardEntry* Find(std::uint32_t serial) const;
  // Remonte une copie en tête : elle redevient ce que porte le presse-papiers.
  void Promote(std::uint32_t serial, std::uint64_t now_ms);
  void TogglePin(std::uint32_t serial);
  // LE TEXTE D'UNE LIGNE, REMPLACÉ À SA PLACE : elle garde son rang, son
  // épingle, et se reclasse à son nouveau contenu. Sans effet sur une image ou
  // pour un texte vide.
  //
  // ⚠ UNE AUTRE LIGNE QUI PORTAIT DÉJÀ CE TEXTE SE FOND DANS CELLE-CI, épingle
  // comprise : deux lignes identiques, c'est ce que la remontée évite partout.
  void Rewrite(std::uint32_t serial, std::string_view text);
  void Forget(std::uint32_t serial);
  // Tout, sauf les épingles.
  void ForgetUnpinned();

  // LE PRESSE-PAPIERS A CHANGÉ AILLEURS : plus aucune ligne n'est « en cours ».
  void LoseCurrent() noexcept { current_serial_ = 0; }
  [[nodiscard]] std::uint32_t current_serial() const noexcept { return current_serial_; }

  // La plus récente d'abord.
  [[nodiscard]] std::span<const ClipboardEntry> entries() const noexcept { return entries_; }
  // Grandit à chaque changement : qui garde des vignettes s'y règle.
  [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }

  // LA VUE DE LA FENÊTRE. Les textes pointent dans cet historique : elle ne vaut
  // que jusqu'au prochain changement.
  [[nodiscard]] std::vector<ro::ui::ClipEntryView> View(std::uint64_t now_ms) const;

 private:
  // Pose une entrée en tête, retire de quoi tenir la capacité et le budget.
  void PushFront(ClipboardEntry entry);
  void KeepWithinCapacity();
  void KeepWithinImageBudget();
  [[nodiscard]] std::uint32_t NextSerial() noexcept { return ++last_serial_; }

  bool recording_ = false;
  std::size_t capacity_ = kClipboardHistoryCapacity;
  std::vector<ClipboardEntry> entries_;
  std::uint32_t last_serial_ = 0;
  std::uint32_t current_serial_ = 0;
  std::uint64_t revision_ = 0;
};

}  // namespace moonclient
