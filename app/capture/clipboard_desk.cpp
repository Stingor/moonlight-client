#include "capture/clipboard_desk.h"

#include <string>
#include <utility>

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <imgui.h>

#include "ro/core/log.h"

#include "capture/capture_clipboard.h"

namespace moonclient {
namespace {

// Deux regards par seconde sur le presse-papiers du système, fenêtre ouverte :
// assez pour qu'une copie faite ailleurs éteigne la ligne « en cours » avant
// qu'on y revienne, assez peu pour ne pas le disputer aux autres applications.
constexpr std::uint64_t kForeignCheckEveryMs = 500;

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

ClipboardDesk::~ClipboardDesk() { StopListening(); }

void ClipboardDesk::Tap(ImGuiContext* context, const char* text) {
  auto* desk = static_cast<ClipboardDesk*>(ImGui::GetPlatformIO().Platform_ClipboardUserData);
  if (desk == nullptr) {
    return;
  }
  if (desk->forward_ != nullptr) {
    desk->forward_(context, text);
  }
  if (text != nullptr) {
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

std::optional<bool> ClipboardDesk::Advance(ClipboardRound& round, bool recording,
                                           ro::ui::ChatInputState* chat_input) {
  const std::uint64_t now_ms = SDL_GetTicks();
  history_.SetRecording(recording);
  Listen();

  std::optional<bool> wanted;
  const ro::ui::ClipboardWindowAsk ask = std::exchange(round.ask, {});
  if (ask.verb == ro::ui::ClipVerb::kStartRecording) {
    wanted = true;
  } else if (ask.verb == ro::ui::ClipVerb::kStopRecording) {
    wanted = false;
  } else {
    Play(ask, chat_input, now_ms);
  }

  if (round.state.open) {
    WatchForeignCopy(now_ms);
  }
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
  round.view = ro::ui::ClipboardWindowView{.recording = history_.recording(),
                                           .entries = rows_,
                                           .capacity = kClipboardHistoryCapacity,
                                           .chat_available = chat_input != nullptr};
  return wanted;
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
