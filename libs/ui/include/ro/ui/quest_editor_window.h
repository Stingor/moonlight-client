#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "ro/ui/skin_art.h"

namespace ro::ui {

// ── UNE QUÊTE, RETOUCHÉE PAR LE STAFF ──────────────────────────────────────
//
// Le titre, le résumé et la description d'une quête, tels que `quests.yml` les
// écrit — balises comprises : `<NAVI>`, `<ITEM>`, `<MOBL>`, `^RRGGBB`. Ctrl+V
// colle là où est le curseur une balise copiée depuis « Outils du staff », et
// l'aperçu rend la description comme le journal la montrera.
//
// La fenêtre ne change RIEN : elle pose une intention, que `app` écrit dans le
// delta des quêtes et qu'un script porte ensuite dans la table du dépôt. Voir
// `app/quest/quest_delta.h`. Elle ne possède rien du jeu : elle tient sa saisie ;
// `app` compose ce qu'elle montre et route ce qu'elle demande.

inline constexpr const char* kQuestEditorId = "quest_editor";
inline constexpr std::size_t kQuestEditorLineBytes = 512;
inline constexpr std::size_t kQuestEditorDescriptionBytes = 16384;

struct QuestEditorState {
  bool open = false;
  // Mise au premier plan à la prochaine image.
  bool raise = false;
  std::uint32_t quest_id = 0;
  // LA SAISIE EST REMPLIE depuis la vue tant que ce drapeau est baissé : à
  // l'ouverture, à « Rétablir », et après une retouche oubliée.
  bool filled = false;
  std::array<char, kQuestEditorLineBytes> title{};
  std::array<char, kQuestEditorLineBytes> summary{};
  // Les sauts de ligne de la saisie sont ceux de la description.
  std::array<char, kQuestEditorDescriptionBytes> description{};
};

struct QuestEditorView {
  std::uint32_t quest_id = 0;
  // La quête est au catalogue ; sinon la retouche créera son entrée.
  bool known = false;
  // Ce que la saisie montre en s'ouvrant : la retouche en attente s'il y en a
  // une, sinon le catalogue.
  std::string_view title;
  std::string_view summary;
  std::string_view description;
  // Une retouche de texte attend le script pour CETTE quête ; et combien de
  // quêtes en ont une, PNJ posés compris.
  bool pending = false;
  std::size_t pending_count = 0;
  // Ce que le dernier geste a donné, et s'il a réussi ; vide : rien à dire.
  std::string_view notice;
  bool notice_ok = true;
};

struct QuestEditorAnswer {
  // « Enregistrer » : `app` relit la saisie dans l'état.
  bool save = false;
  // « Oublier la retouche » de cette quête ; son PNJ posé reste.
  bool forget = false;
};

// Ouvre la fenêtre au premier plan sur cette quête, sa saisie remplie de nouveau.
void OpenQuestEditor(QuestEditorState& state, std::uint32_t quest_id);

[[nodiscard]] QuestEditorAnswer DrawQuestEditor(QuestEditorState& state,
                                                const QuestEditorView& view, const SkinArt& art);

}  // namespace ro::ui
