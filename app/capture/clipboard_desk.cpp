#include "capture/clipboard_desk.h"

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <imgui.h>

#include "ro/core/log.h"
#include "ro/vfs/item_name.h"

#include "capture/capture_clipboard.h"
#include "capture/clipboard_history_file.h"
#include "chat/copied_place.h"

namespace moonclient {
namespace {

// LE NOM D'UN ITEM DONT LA BALISE NE PORTE QUE DES CODES, composé comme le fil
// le compose : raffinement, cartes et options compris. Sans tables, son
// identifiant.
[[nodiscard]] std::string ClipboardItemName(const ro::vfs::ItemLink& item,
                                            const ClipboardLinkContext& context) {
  if (context.items != nullptr && context.item_words != nullptr) {
    std::string name = ro::vfs::ItemNameText(ro::vfs::ComposeItemName(
        ro::vfs::ItemLinkNameFacts(item), *context.items, *context.item_words));
    if (!name.empty()) {
      return name;
    }
  }
  return "#" + std::to_string(item.item_id);
}

// Deux regards par seconde sur le presse-papiers du système, fenêtre ouverte :
// assez pour qu'une copie faite ailleurs éteigne la ligne « en cours » avant
// qu'on y revienne, assez peu pour ne pas le disputer aux autres applications.
constexpr std::uint64_t kForeignCheckEveryMs = 500;

// LE DÉLAI AVANT DE RÉÉCRIRE LE FICHIER GARDÉ : une rafale de copies — un
// Ctrl+C répété, une ligne modifiée puis recopiée — n'écrit qu'une fois.
constexpr std::uint64_t kKeptWriteDelayMs = 2000;

}  // namespace

void CopyTextToClipboard(std::string_view text) {
  const std::string kept(text);
  if (ImGui::GetCurrentContext() != nullptr) {
    ImGui::SetClipboardText(kept.c_str());
    return;
  }
  if (!SDL_SetClipboardText(kept.c_str())) {
    ro::core::LogWarning("presse-papiers refusé : {}", SDL_GetError());
  }
}

ClipboardDesk::~ClipboardDesk() {
  StopListening();
  // ⚠ LA DERNIÈRE COPIE NE SE PERD PAS À LA FERMETURE : elle part avant le
  // délai.
  if (!kept_file_.empty() && kept_revision_ != history_.revision()) {
    WriteKept(SDL_GetTicks());
  }
}

void ClipboardDesk::Tap(ImGuiContext* context, const char* text) {
  auto* desk = static_cast<ClipboardDesk*>(ImGui::GetPlatformIO().Platform_ClipboardUserData);
  if (desk == nullptr) {
    return;
  }
  if (desk->forward_ != nullptr) {
    desk->forward_(context, text);
  }
  if (text != nullptr && !desk->quiet_) {
    desk->history_.NoteText(text, SDL_GetTicks());
  }
}

void ClipboardDesk::Listen() {
  ImGuiContext* context = ImGui::GetCurrentContext();
  if (context == nullptr) {
    return;
  }
  ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
  if (context == listened_ && platform.Platform_SetClipboardTextFn == &ClipboardDesk::Tap) {
    return;
  }
  // ⚠ UN CONTEXTE NEUF — l'interface rouverte — REPREND SA PROPRE FONCTION :
  // celle de l'ancien est morte avec lui.
  forward_ = platform.Platform_SetClipboardTextFn;
  platform.Platform_SetClipboardTextFn = &ClipboardDesk::Tap;
  platform.Platform_ClipboardUserData = this;
  listened_ = context;
}

void ClipboardDesk::StopListening() noexcept {
  // Rien à rendre si le contexte écouté n'est plus le contexte courant : soit
  // il est mort, soit un autre a pris sa place et n'a jamais été écouté.
  if (listened_ == nullptr || ImGui::GetCurrentContext() != listened_) {
    listened_ = nullptr;
    return;
  }
  ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
  if (platform.Platform_SetClipboardTextFn == &ClipboardDesk::Tap) {
    platform.Platform_SetClipboardTextFn = forward_;
    platform.Platform_ClipboardUserData = nullptr;
  }
  listened_ = nullptr;
}

ClipboardDeskAsk ClipboardDesk::Advance(ClipboardRound& round, const ClipboardKeeping& keeping,
                                        ro::ui::ChatInputState* chat_input,
                                        const ClipboardLinkContext& context) {
  const std::uint64_t now_ms = SDL_GetTicks();
  history_.SetRecording(keeping.recording);
  history_.SetCapacity(keeping.capacity);
  Listen();

  ClipboardDeskAsk wanted;
  const ro::ui::ClipboardWindowAsk ask = std::exchange(round.ask, {});
  if (ask.verb == ro::ui::ClipVerb::kStartRecording) {
    wanted.recording = true;
  } else if (ask.verb == ro::ui::ClipVerb::kStopRecording) {
    wanted.recording = false;
  } else if (ask.verb == ro::ui::ClipVerb::kDescribe ||
             ask.verb == ro::ui::ClipVerb::kStaffSummon) {
    if (const ClipboardEntry* entry = history_.Find(ask.serial); entry != nullptr) {
      if (entry->kind == ro::ui::ClipKind::kItem) {
        wanted.item = ReadCopiedItem(entry->text);
      } else {
        wanted.monster = ReadCopiedMonster(entry->text);
      }
      wanted.summon = ask.verb == ro::ui::ClipVerb::kStaffSummon;
    }
  } else if (ask.verb == ro::ui::ClipVerb::kGoTo || ask.verb == ro::ui::ClipVerb::kStaffWarp) {
    // ⚠ RELU DANS LA COPIE, pas dans la vue : la ligne a pu changer de rang.
    if (const ClipboardEntry* entry = history_.Find(ask.serial); entry != nullptr) {
      wanted.place = ReadCopiedPlace(entry->text);
      wanted.warp = ask.verb == ro::ui::ClipVerb::kStaffWarp;
    }
  } else {
    Play(ask, chat_input, now_ms);
  }

  if (round.state.open || round.docked) {
    WatchForeignCopy(now_ms);
  }
  KeepOnDisk(keeping, now_ms);
  KeepThumbnails();
  rows_ = history_.View(now_ms);
  for (ro::ui::ClipEntryView& row : rows_) {
    const ClipboardEntry* entry = history_.Find(row.serial);
    const auto texture = thumbnails_.find(row.serial);
    if (entry != nullptr && texture != thumbnails_.end()) {
      row.thumbnail_texture = texture->second.name();
      row.thumbnail_width_px = static_cast<float>(entry->thumbnail.width);
      row.thumbnail_height_px = static_cast<float>(entry->thumbnail.height);
    }
  }
  MarkLinks(context);
  round.view = ro::ui::ClipboardWindowView{.recording = history_.recording(),
                                           .entries = rows_,
                                           .capacity = history_.capacity(),
                                           .chat_available = chat_input != nullptr,
                                           .staff_tools = context.staff_tools,
                                           .docked = round.docked};
  return wanted;
}

void ClipboardDesk::MarkLinks(const ClipboardLinkContext& context) {
  // ⚠ TOUS LES LIBELLÉS D'ABORD, LES VUES ENSUITE : un vecteur qui grandit
  // déplace ses chaînes, et une vue prise avant pointerait dans le vide.
  link_labels_.clear();
  std::vector<std::size_t> linked_rows;
  // Les lignes dont le nom composé remplace l'aperçu, par rang dans les libellés.
  std::vector<std::size_t> named_rows;
  for (std::size_t rank = 0; rank < rows_.size(); ++rank) {
    ro::ui::ClipEntryView& row = rows_[rank];
    if (row.kind == ro::ui::ClipKind::kPlace) {
      if (const std::optional<ro::ui::RichPlace> place = ReadCopiedPlace(row.text)) {
        row.reachable = true;
        link_labels_.push_back(CopiedPlaceLabel(*place));
        linked_rows.push_back(rank);
      }
    } else if (row.kind == ro::ui::ClipKind::kItem) {
      if (const std::optional<ro::vfs::ItemLink> item = ReadCopiedItem(row.text)) {
        row.describable = true;
        const std::string_view written = CopiedItemShownName(row.text);
        if (!written.empty()) {
          link_labels_.emplace_back(written);
        } else {
          link_labels_.push_back(ClipboardItemName(*item, context));
          named_rows.push_back(link_labels_.size() - 1);
        }
        linked_rows.push_back(rank);
      }
    } else if (row.kind == ro::ui::ClipKind::kMonster) {
      if (const std::optional<MonsterLink> monster = ReadCopiedMonster(row.text)) {
        row.describable = true;
        link_labels_.push_back(MonsterLinkName(*monster));
        linked_rows.push_back(rank);
      }
    }
  }
  for (std::size_t label = 0; label < linked_rows.size(); ++label) {
    rows_[linked_rows[label]].detail = link_labels_[label];
  }
  for (const std::size_t label : named_rows) {
    rows_[linked_rows[label]].shown = link_labels_[label];
  }
}

void ClipboardDesk::KeepOnDisk(const ClipboardKeeping& keeping, std::uint64_t now_ms) {
  const bool wanted = keeping.recording && keeping.saved && !keeping.file.empty();
  if (!wanted) {
    if (!kept_file_.empty() || !absence_checked_) {
      ForgetClipboardHistoryFile(kept_file_.empty() ? keeping.file : kept_file_);
      kept_file_.clear();
      write_due_ms_ = 0;
      absence_checked_ = true;
    }
    return;
  }
  if (kept_file_ != keeping.file) {
    // LA GARDE S'ALLUME : ce que le fichier tenait revient derrière les copies
    // de la session, et le fichier se réécrit avec elles.
    kept_file_ = keeping.file;
    history_.Restore(LoadClipboardHistory(kept_file_), now_ms);
    kept_revision_ = history_.revision();
    write_due_ms_ = now_ms;
    absence_checked_ = false;
  }
  if (history_.revision() != kept_revision_ && write_due_ms_ == 0) {
    write_due_ms_ = now_ms + kKeptWriteDelayMs;
  }
  if (write_due_ms_ != 0 && now_ms >= write_due_ms_) {
    WriteKept(now_ms);
  }
}

void ClipboardDesk::WriteKept(std::uint64_t now_ms) {
  static_cast<void>(SaveClipboardHistory(kept_file_, history_.Saved(now_ms)));
  kept_revision_ = history_.revision();
  write_due_ms_ = 0;
}

void ClipboardDesk::Play(const ro::ui::ClipboardWindowAsk& ask, ro::ui::ChatInputState* chat_input,
                         std::uint64_t now_ms) {
  const ClipboardEntry* entry = history_.Find(ask.serial);
  switch (ask.verb) {
    case ro::ui::ClipVerb::kCopy:
      if (entry != nullptr) {
        Recopy(*entry, now_ms);
      }
      return;
    case ro::ui::ClipVerb::kPasteInChat:
      // ⚠ PAR LA SAISIE ET NON PAR LE PRESSE-PAPIERS : le collage ne doit pas
      // écraser ce que le joueur y tient en ce moment.
      if (entry != nullptr && chat_input != nullptr && !entry->text.empty() &&
          ro::ui::AppendPendingInsert(*chat_input, entry->text)) {
        chat_input->unfolded = true;
        chat_input->focus_on_whisper = false;
        chat_input->wants_focus = true;
      }
      return;
    case ro::ui::ClipVerb::kRewrite:
      // CORRIGÉE, ELLE REPART : la ligne prend le texte, puis le presse-papiers,
      // et remonte en tête.
      history_.Rewrite(ask.serial, ask.text);
      if (const ClipboardEntry* rewritten = history_.Find(ask.serial);
          rewritten != nullptr && rewritten->text == ask.text) {
        // ⚠ SANS L'ÉCOUTE, PUIS REMONTÉE : notée, la copie compterait une
        // répétition de la ligne de tête qu'elle est déjà.
        quiet_ = true;
        CopyTextToClipboard(rewritten->text);
        quiet_ = false;
        history_.Promote(ask.serial, now_ms);
      }
      return;
    case ro::ui::ClipVerb::kTogglePin:
      history_.TogglePin(ask.serial);
      return;
    case ro::ui::ClipVerb::kForget:
      history_.Forget(ask.serial);
      return;
    case ro::ui::ClipVerb::kForgetAll:
      history_.ForgetUnpinned();
      return;
    case ro::ui::ClipVerb::kNothing:
    case ro::ui::ClipVerb::kStartRecording:
    case ro::ui::ClipVerb::kStopRecording:
    case ro::ui::ClipVerb::kGoTo:
    case ro::ui::ClipVerb::kStaffWarp:
    case ro::ui::ClipVerb::kDescribe:
    case ro::ui::ClipVerb::kStaffSummon:
      return;
  }
}

void ClipboardDesk::Recopy(const ClipboardEntry& entry, std::uint64_t now_ms) {
  const std::uint32_t serial = entry.serial;
  if (!entry.text.empty()) {
    // L'écoute la note, et la remonte en tête : c'est la même copie.
    CopyTextToClipboard(entry.text);
    return;
  }
  const bool placed = !entry.animation.empty() ? PutAnimationOnClipboard(entry.animation)
                      : !entry.picture.empty() ? PutPictureOnClipboard(entry.picture)
                                               : false;
  if (placed) {
    history_.Promote(serial, now_ms);
  }
}

void ClipboardDesk::WatchForeignCopy(std::uint64_t now_ms) {
  if (now_ms < next_foreign_check_ms_) {
    return;
  }
  next_foreign_check_ms_ = now_ms + kForeignCheckEveryMs;
  const ClipboardEntry* current = history_.Find(history_.current_serial());
  if (current == nullptr) {
    return;
  }
  if (current->text.empty()) {
    // Une image en cours : un texte apparu ailleurs l'a remplacée.
    if (SDL_HasClipboardText()) {
      history_.LoseCurrent();
    }
    return;
  }
  char* held = SDL_GetClipboardText();
  if (held != nullptr && current->text != held) {
    history_.LoseCurrent();
  }
  SDL_free(held);
}

void ClipboardDesk::KeepThumbnails() {
  if (thumbnails_revision_ == history_.revision()) {
    return;
  }
  thumbnails_revision_ = history_.revision();
  std::erase_if(thumbnails_,
                [&](const auto& kept) { return history_.Find(kept.first) == nullptr; });
  for (const ClipboardEntry& entry : history_.entries()) {
    if (entry.thumbnail.empty() || thumbnails_.contains(entry.serial)) {
      continue;
    }
    auto texture =
        ro::render::GlTexture::Upload(entry.thumbnail, ro::render::GlTexture::Filtering::kAtlas);
    if (texture.has_value()) {
      thumbnails_.emplace(entry.serial, std::move(*texture));
    }
  }
}

}  // namespace moonclient
