#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/chat_strip.h"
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

// LE BROUILLON D'UNE LIGNE MODIFIÉE, terminaison comprise. Une copie plus
// longue ne se modifie pas : la tronquer en silence perdrait sa fin.
inline constexpr std::size_t kClipboardDraftSize = 4096;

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
  // Un lien de monstre, `<MOBL>`.
  kMonster,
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
  // UN LIEU QUE LA NAVIGATION SAIT REJOINDRE, lu par `app` dans la balise : la
  // ligne offre « S'y rendre », et « S'y téléporter » au staff. `detail` dit
  // alors la carte et la case.
  bool reachable = false;
  // UN MONSTRE OU UN ITEM DONT LA FICHE S'OUVRE, lu par `app` dans sa
  // balise : la ligne offre « Fiche », et au staff « Invoquer » ou « Obtenir ».
  // `detail` dit alors son nom.
  bool describable = false;
  // CE QUE LA LIGNE MONTRE À LA PLACE DE SON TEXTE, quand `app` sait mieux le
  // dire : le nom d'un item dont la balise ne porte que des codes. Vide : son
  // aperçu.
  std::string_view shown;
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
  // LE STAFF : un lieu offre aussi de s'y téléporter, un monstre de
  // l'invoquer, un item de l'obtenir. ⚠ CE DROIT NE DÉCIDE QUE DE CE QUI SE MONTRE : `app` le relit
  // au geste, et le serveur le revalide.
  bool staff_tools = false;
  // RANGÉ DANS UNE CONVERSATION : sa fenêtre ne se dessine pas, son onglet
  // peint le corps à sa place.
  bool docked = false;
};

struct ClipboardWindowState {
  bool open = false;
  // Épinglée par la barre de titre : Échap ne la ferme plus.
  bool pinned = false;
  // Où elle naît à la prochaine image, en pixels d'écran : là où son onglet a
  // été lâché hors de toute bande.
  std::optional<ImVec2> place_at;
  // Sa barre de titre est tirée : lâchée sur une bande d'onglets, elle s'y range.
  bool title_dragging = false;
  // Au premier plan à la prochaine image : la touche qui l'ouvre la montre.
  bool raise = false;
  std::array<char, kClipboardFilterSize> filter = {};
  // LA LIGNE EN COURS DE MODIFICATION, zéro pour aucune, et son brouillon.
  std::uint32_t editing_serial = 0;
  std::array<char, kClipboardDraftSize> draft = {};
  // Le champ prend le clavier à sa première image.
  bool draft_focus = false;
  // Le curseur va au bout du brouillon à sa première image active.
  bool draft_cursor_pending = false;
  // Échap a annulé la modification à cette image : la fenêtre ne doit pas se
  // fermer sur la même touche. `app` le lit et le remet à faux.
  bool escape_taken = false;
};

// Une copie de texte que le brouillon peut tenir en entier.
[[nodiscard]] bool ClipEditable(const ClipEntryView& entry) noexcept;

enum class ClipVerb : std::uint8_t {
  kNothing,
  kCopy,
  kPasteInChat,
  kTogglePin,
  kForget,
  kForgetAll,
  kStartRecording,
  kStopRecording,
  // Le guidage de la navigation vers le lieu de la ligne.
  kGoTo,
  // Le `@warp` du staff vers le lieu de la ligne.
  kStaffWarp,
  // La fiche du monstre ou de l'item de la ligne.
  kDescribe,
  // Le staff en fait venir un exemplaire : `@monster` d'un monstre, `@item`
  // d'un item.
  kStaffSummon,
  // Le texte de la ligne remplacé par `text`, puis recopié.
  kRewrite,
};

// OÙ RANGER L'HISTORIQUE : une fenêtre de conversation, et le rang qu'il y
// prendra dans SA bande — moins un pour tout au bout.
struct ClipboardDock {
  std::uint32_t group = 0;
  int rank = -1;
};

struct ClipboardWindowAsk {
  ClipVerb verb = ClipVerb::kNothing;
  std::uint32_t serial = 0;
  // Le nouveau texte, pour `kRewrite`.
  std::string text;
  // Le ranger dans une conversation : lâché sur une bande, ou par sa barre.
  std::optional<ClipboardDock> dock;
};

// Les lignes que le filtre retient, par rang dans `entries`. La casse est
// ignorée sur l'ASCII, comme partout ailleurs.
[[nodiscard]] bool ClipMatchesFilter(const ClipEntryView& entry, std::string_view filter);

// Dessine l'historique dans SA fenêtre, s'il est ouvert et pas rangé.
//
// `board` porte les bandes d'onglets de la conversation telles que cette image
// les a dessinées : lâchée sur l'une d'elles par sa barre de titre, la fenêtre
// demande à s'y ranger. ⚠ À APPELER APRÈS LES FENÊTRES DE CONVERSATION.
[[nodiscard]] ClipboardWindowAsk DrawClipboardWindow(const ClipboardWindowView& view,
                                                     ClipboardWindowState& state,
                                                     const SkinArt& art,
                                                     const ChatDragBoard* board = nullptr);

// LE CORPS SEUL, dans la place donnée et à partir du curseur : ce qu'un onglet
// de conversation peint quand l'historique y est rangé.
[[nodiscard]] ClipboardWindowAsk DrawClipboardBody(const ClipboardWindowView& view,
                                                   ClipboardWindowState& state, const SkinArt& art,
                                                   ImVec2 size);

}  // namespace ro::ui
