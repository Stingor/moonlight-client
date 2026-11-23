#include "capture/clipboard_history.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <iterator>
#include <string>
#include <utility>

#include "ro/core/i18n.h"

namespace moonclient {
namespace {

constexpr std::uint64_t kMillisecondsPerSecond = 1000;
constexpr int kChannels = 4;

[[nodiscard]] std::string PictureDetail(const ro::formats::Image& image) {
  char text[64];
  std::snprintf(text, sizeof(text), ro::core::Tr("%d × %d"), image.width, image.height);
  return text;
}

[[nodiscard]] std::string AnimationDetail(const ro::formats::Image& frame, std::size_t frames) {
  char text[96];
  std::snprintf(text, sizeof(text), ro::core::Tr("%d × %d · %zu images"), frame.width, frame.height,
                frames);
  return text;
}

}  // namespace

ro::formats::Image ShrinkForThumbnail(const ro::formats::Image& image, int longest_px) {
  ro::formats::Image small;
  if (image.empty() || image.width <= 0 || image.height <= 0 || longest_px <= 0) {
    return small;
  }
  const int longest = std::max(image.width, image.height);
  if (longest <= longest_px) {
    small.width = image.width;
    small.height = image.height;
    small.pixels = image.pixels;
    return small;
  }
  small.width = std::max(1, image.width * longest_px / longest);
  small.height = std::max(1, image.height * longest_px / longest);
  small.pixels.resize(static_cast<std::size_t>(small.width) *
                      static_cast<std::size_t>(small.height) * kChannels);
  for (int y = 0; y < small.height; ++y) {
    const int top = y * image.height / small.height;
    const int bottom = std::max(top + 1, (y + 1) * image.height / small.height);
    for (int x = 0; x < small.width; ++x) {
      const int left = x * image.width / small.width;
      const int right = std::max(left + 1, (x + 1) * image.width / small.width);
      std::array<std::uint32_t, kChannels> sum = {};
      for (int from_y = top; from_y < bottom; ++from_y) {
        for (int from_x = left; from_x < right; ++from_x) {
          const std::size_t at =
              ((static_cast<std::size_t>(from_y) * static_cast<std::size_t>(image.width)) +
               static_cast<std::size_t>(from_x)) *
              kChannels;
          for (int channel = 0; channel < kChannels; ++channel) {
            sum[static_cast<std::size_t>(channel)] +=
                image.pixels[at + static_cast<std::size_t>(channel)];
          }
        }
      }
      const auto count = static_cast<std::uint32_t>((bottom - top) * (right - left));
      const std::size_t to =
          ((static_cast<std::size_t>(y) * static_cast<std::size_t>(small.width)) +
           static_cast<std::size_t>(x)) *
          kChannels;
      for (int channel = 0; channel < kChannels; ++channel) {
        small.pixels[to + static_cast<std::size_t>(channel)] =
            static_cast<std::uint8_t>(sum[static_cast<std::size_t>(channel)] / count);
      }
    }
  }
  return small;
}

void ClipboardHistory::SetRecording(bool recording) {
  if (recording == recording_) {
    return;
  }
  recording_ = recording;
  if (!recording_) {
    entries_.clear();
    entries_.shrink_to_fit();
    current_serial_ = 0;
  }
  ++revision_;
}

void ClipboardHistory::NoteText(std::string_view text, std::uint64_t now_ms) {
  if (!recording_ || text.empty()) {
    return;
  }
  const auto same = std::ranges::find_if(entries_, [&](const ClipboardEntry& entry) {
    return entry.kind != ro::ui::ClipKind::kAnimation && entry.kind != ro::ui::ClipKind::kPicture &&
           entry.text == text;
  });
  if (same != entries_.end()) {
    ClipboardEntry kept = std::move(*same);
    const bool already_first = same == entries_.begin();
    entries_.erase(same);
    kept.repeats = already_first ? kept.repeats + 1 : 1;
    kept.noted_ms = now_ms;
    PushFront(std::move(kept));
    return;
  }
  ClipboardEntry entry;
  entry.serial = NextSerial();
  entry.kind = ro::ui::ClassifyClip(text);
  entry.text = std::string(text);
  entry.noted_ms = now_ms;
  PushFront(std::move(entry));
}

void ClipboardHistory::NoteAnimation(std::vector<std::uint8_t> gif,
                                     const ro::formats::Image& first_frame, std::size_t frame_count,
                                     std::uint64_t now_ms) {
  if (!recording_ || gif.empty()) {
    return;
  }
  ClipboardEntry entry;
  entry.serial = NextSerial();
  entry.kind = ro::ui::ClipKind::kAnimation;
  entry.detail = AnimationDetail(first_frame, frame_count);
  entry.noted_ms = now_ms;
  entry.animation = std::move(gif);
  entry.thumbnail = ShrinkForThumbnail(first_frame, kClipboardThumbnailLongestPx);
  PushFront(std::move(entry));
}

void ClipboardHistory::NotePicture(ro::formats::Image picture, std::uint64_t now_ms) {
  if (!recording_ || picture.empty()) {
    return;
  }
  ClipboardEntry entry;
  entry.serial = NextSerial();
  entry.kind = ro::ui::ClipKind::kPicture;
  entry.detail = PictureDetail(picture);
  entry.noted_ms = now_ms;
  entry.thumbnail = ShrinkForThumbnail(picture, kClipboardThumbnailLongestPx);
  entry.picture = std::move(picture);
  PushFront(std::move(entry));
}

const ClipboardEntry* ClipboardHistory::Find(std::uint32_t serial) const {
  const auto found = std::ranges::find(entries_, serial, &ClipboardEntry::serial);
  return found == entries_.end() ? nullptr : &*found;
}

void ClipboardHistory::Promote(std::uint32_t serial, std::uint64_t now_ms) {
  const auto found = std::ranges::find(entries_, serial, &ClipboardEntry::serial);
  if (found == entries_.end()) {
    return;
  }
  ClipboardEntry kept = std::move(*found);
  entries_.erase(found);
  kept.noted_ms = now_ms;
  kept.repeats = 1;
  PushFront(std::move(kept));
}

void ClipboardHistory::TogglePin(std::uint32_t serial) {
  const auto found = std::ranges::find(entries_, serial, &ClipboardEntry::serial);
  if (found != entries_.end()) {
    found->pinned = !found->pinned;
    ++revision_;
  }
}

void ClipboardHistory::Rewrite(std::uint32_t serial, std::string_view text) {
  auto found = std::ranges::find(entries_, serial, &ClipboardEntry::serial);
  if (text.empty() || found == entries_.end() || found->text.empty() || found->text == text) {
    return;
  }
  bool pinned = found->pinned;
  const auto twin = std::ranges::find_if(entries_, [&](const ClipboardEntry& entry) {
    return entry.serial != serial && !entry.text.empty() && entry.text == text;
  });
  if (twin != entries_.end()) {
    pinned = pinned || twin->pinned;
    if (current_serial_ == twin->serial) {
      current_serial_ = 0;
    }
    entries_.erase(twin);
    found = std::ranges::find(entries_, serial, &ClipboardEntry::serial);
  }
  found->text = std::string(text);
  found->kind = ro::ui::ClassifyClip(text);
  found->repeats = 1;
  found->pinned = pinned;
  // Le presse-papiers porte encore l'ancien texte : la ligne n'est plus en cours.
  if (current_serial_ == serial) {
    current_serial_ = 0;
  }
  ++revision_;
}

void ClipboardHistory::Forget(std::uint32_t serial) {
  const auto removed =
      std::erase_if(entries_, [&](const ClipboardEntry& entry) { return entry.serial == serial; });
  if (removed > 0) {
    if (current_serial_ == serial) {
      current_serial_ = 0;
    }
    ++revision_;
  }
}

void ClipboardHistory::ForgetUnpinned() {
  std::erase_if(entries_, [](const ClipboardEntry& entry) { return !entry.pinned; });
  if (Find(current_serial_) == nullptr) {
    current_serial_ = 0;
  }
  ++revision_;
}

std::vector<ro::ui::ClipEntryView> ClipboardHistory::View(std::uint64_t now_ms) const {
  std::vector<ro::ui::ClipEntryView> rows;
  rows.reserve(entries_.size());
  for (const ClipboardEntry& entry : entries_) {
    const std::uint64_t age_ms = now_ms > entry.noted_ms ? now_ms - entry.noted_ms : 0;
    rows.push_back(ro::ui::ClipEntryView{
        .serial = entry.serial,
        .kind = entry.kind,
        .text = entry.text,
        .detail = entry.detail,
        .age_s = static_cast<std::uint32_t>(age_ms / kMillisecondsPerSecond),
        .repeats = entry.repeats,
        .pinned = entry.pinned,
        .current = entry.serial == current_serial_,
        .available = entry.available(),
    });
  }
  return rows;
}

void ClipboardHistory::PushFront(ClipboardEntry entry) {
  current_serial_ = entry.serial;
  entries_.insert(entries_.begin(), std::move(entry));
  KeepWithinCapacity();
  KeepWithinImageBudget();
  ++revision_;
}

void ClipboardHistory::SetCapacity(std::size_t capacity) {
  const std::size_t bounded =
      std::clamp(capacity, kClipboardHistoryLeastCapacity, kClipboardHistoryMostCapacity);
  if (bounded == capacity_) {
    return;
  }
  capacity_ = bounded;
  const std::size_t before = entries_.size();
  KeepWithinCapacity();
  if (entries_.size() != before) {
    if (Find(current_serial_) == nullptr) {
      current_serial_ = 0;
    }
    ++revision_;
  }
}

void ClipboardHistory::Restore(std::span<const SavedClip> saved, std::uint64_t now_ms) {
  if (!recording_) {
    return;
  }
  bool added = false;
  for (const SavedClip& clip : saved) {
    const bool present = std::ranges::any_of(entries_, [&](const ClipboardEntry& entry) {
      return !entry.text.empty() && entry.text == clip.text;
    });
    if (clip.text.empty() || present) {
      continue;
    }
    ClipboardEntry entry;
    entry.serial = NextSerial();
    entry.kind = ro::ui::ClassifyClip(clip.text);
    entry.text = clip.text;
    entry.pinned = clip.pinned;
    entry.noted_ms = now_ms > clip.age_ms ? now_ms - clip.age_ms : 0;
    entries_.push_back(std::move(entry));
    added = true;
  }
  if (added) {
    KeepWithinCapacity();
    ++revision_;
  }
}

std::vector<SavedClip> ClipboardHistory::Saved(std::uint64_t now_ms) const {
  std::vector<SavedClip> kept;
  for (const ClipboardEntry& entry : entries_) {
    if (entry.text.empty()) {
      continue;
    }
    kept.push_back(SavedClip{.text = entry.text,
                             .pinned = entry.pinned,
                             .age_ms = now_ms > entry.noted_ms ? now_ms - entry.noted_ms : 0});
  }
  return kept;
}

void ClipboardHistory::KeepWithinCapacity() {
  // La plus ancienne NON ÉPINGLÉE s'en va ; si toutes le sont, la plus ancienne
  // tout court — la capacité est un plafond, pas une suggestion.
  while (entries_.size() > capacity_) {
    auto oldest = std::find_if(entries_.rbegin(), entries_.rend(),
                               [](const ClipboardEntry& entry) { return !entry.pinned; });
    if (oldest == entries_.rend()) {
      entries_.pop_back();
    } else {
      entries_.erase(std::next(oldest).base());
    }
  }
}

void ClipboardHistory::KeepWithinImageBudget() {
  std::size_t total = 0;
  for (const ClipboardEntry& entry : entries_) {
    total += entry.payload_bytes();
  }
  // De la plus ancienne vers la plus récente, épingles en dernier ; la tête,
  // qui vient d'être copiée, garde toujours son contenu.
  for (const bool pinned_pass : {false, true}) {
    for (auto entry = entries_.rbegin();
         entry != entries_.rend() && total > kClipboardImageBudgetBytes; ++entry) {
      if (entry->pinned != pinned_pass || std::next(entry) == entries_.rend()) {
        continue;
      }
      total -= entry->payload_bytes();
      entry->animation.clear();
      entry->animation.shrink_to_fit();
      entry->picture = ro::formats::Image();
    }
  }
}

}  // namespace moonclient
