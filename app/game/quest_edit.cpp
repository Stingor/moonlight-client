// LA RETOUCHE D'UNE QUÊTE PAR LE STAFF, dans la boucle de la partie : la
// fenêtre « Quête (staff) », ce qu'elle montre et ce qu'elle écrit dans le
// delta des quêtes. Voir `game/quest_stage.h` et `quest/quest_delta.h`.

#include <algorithm>
#include <string>
#include <utility>

#include "ro/core/i18n.h"

#include "game/quest_stage.h"

namespace moonclient {
namespace {

// Le texte d'un tampon de saisie, ses retours chariot ôtés : un Ctrl+V depuis
// Windows en apporte, la table n'en veut pas.
[[nodiscard]] std::string Typed(const char* buffer) {
  std::string text(buffer);
  std::erase(text, '\r');
  return text;
}

}  // namespace

QuestTexts QuestStage::CatalogTexts(std::uint32_t quest_id) const {
  const QuestInfo* info = catalog_ != nullptr ? catalog_->Find(quest_id) : nullptr;
  if (info == nullptr) {
    return {};
  }
  return QuestTexts{
      .title = info->title, .summary = info->summary, .description = info->description};
}

QuestTexts QuestStage::TextsOf(std::uint32_t quest_id) const {
  QuestTexts texts = CatalogTexts(quest_id);
  if (const QuestDeltaEntry* edit = FindQuestDelta(delta_, quest_id); edit != nullptr) {
    texts.title = edit->title.value_or(texts.title);
    texts.summary = edit->summary.value_or(texts.summary);
    texts.description = edit->description.value_or(texts.description);
  }
  return texts;
}

void QuestStage::FollowEditor(QuestWindows& windows) {
  const ro::ui::QuestEditorAnswer answer = std::exchange(windows.editor_answer, {});
  ro::ui::QuestEditorState& state = windows.editor;
  // 🔴 LE DROIT SE RELIT AU GESTE : la fenêtre a pu rester ouverte quand il est
  // tombé, et une retouche ne s'écrit pas sans lui.
  if (!windows.staff_tools) {
    state.open = false;
    return;
  }
  if (!answer.save && !answer.forget) {
    return;
  }
  const std::uint32_t quest_id = state.quest_id;
  // ⚠ RELU AVANT D'ÉCRIRE : un autre client, sur la même installation, a pu
  // retoucher les siennes depuis.
  std::vector<QuestDeltaEntry> entries = LoadQuestDelta(client_root_);
  if (answer.save) {
    PutQuestTexts(entries, quest_id, ro::core::CurrentLanguage(),
                  QuestTexts{.title = Typed(state.title.data()),
                             .summary = Typed(state.summary.data()),
                             .description = Typed(state.description.data())},
                  CatalogTexts(quest_id));
  } else {
    ForgetQuestTexts(entries, quest_id);
  }
  if (!SaveQuestDelta(client_root_, entries)) {
    editor_notice_ = ro::core::Tr("Le delta des quêtes n'a pas pu s'écrire : rien n'est retenu.");
    editor_notice_ok_ = false;
    return;
  }
  delta_ = std::move(entries);
  const QuestDeltaEntry* kept = FindQuestDelta(delta_, quest_id);
  if (answer.forget) {
    editor_notice_ = ro::core::Tr("Retouche oubliée : la quête revient au catalogue.");
    // La saisie se remplit de nouveau, depuis le catalogue.
    state.filled = false;
  } else if (kept == nullptr || !kept->retouches_text()) {
    editor_notice_ = ro::core::Tr("Rien ne diffère du catalogue : aucune retouche retenue.");
  } else {
    editor_notice_ = ro::core::Tr(
        "Retouche enregistrée dans savedata\\quest_delta.yml : le journal la montre déjà.");
  }
  editor_notice_ok_ = true;
}

void QuestStage::ComposeEditor(QuestWindows& windows) {
  windows.editor_view = nullptr;
  if (!windows.editor.open || !windows.staff_tools) {
    return;
  }
  const std::uint32_t quest_id = windows.editor.quest_id;
  editor_start_ = TextsOf(quest_id);
  const QuestDeltaEntry* edit = FindQuestDelta(delta_, quest_id);
  editor_view_ =
      ro::ui::QuestEditorView{.quest_id = quest_id,
                              .known = catalog_ != nullptr && catalog_->Find(quest_id) != nullptr,
                              .title = editor_start_.title,
                              .summary = editor_start_.summary,
                              .description = editor_start_.description,
                              .pending = edit != nullptr && edit->retouches_text(),
                              .pending_count = delta_.size(),
                              .notice = editor_notice_,
                              .notice_ok = editor_notice_ok_};
  windows.editor_view = &editor_view_;
}

}  // namespace moonclient
