// L'HISTORIQUE DU PRESSE-PAPIERS, sans fenêtre : ce qui se note, ce qui
// remonte, ce que la capacité et le budget des images retirent.

#include "capture/clipboard_history.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using moonclient::ClipboardHistory;
using moonclient::kClipboardHistoryCapacity;
using ro::ui::ClipKind;

namespace {

constexpr std::uint64_t kStartMs = 1000;

[[nodiscard]] ro::formats::Image Filled(int width, int height, std::uint8_t value) {
  ro::formats::Image image;
  image.width = width;
  image.height = height;
  image.pixels.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U,
                      value);
  return image;
}

}  // namespace

TEST_CASE("Presse-papiers : éteint, rien ne se note", "[app][clipboard]") {
  ClipboardHistory history;
  history.NoteText("Poring", kStartMs);
  CHECK(history.entries().empty());
}

TEST_CASE("Presse-papiers : la plus récente en tête, et en cours", "[app][clipboard]") {
  ClipboardHistory history;
  history.SetRecording(true);
  history.NoteText("Poring", kStartMs);
  history.NoteText("prontera 150 150", kStartMs + 1);
  REQUIRE(history.entries().size() == 2);
  CHECK(history.entries()[0].text == "prontera 150 150");
  CHECK(history.current_serial() == history.entries()[0].serial);
}

TEST_CASE("Presse-papiers : une copie déjà là remonte au lieu de se dédoubler",
          "[app][clipboard]") {
  ClipboardHistory history;
  history.SetRecording(true);
  history.NoteText("Poring", kStartMs);
  history.NoteText("Lunatic", kStartMs + 1);
  const std::uint32_t poring = history.entries()[1].serial;
  history.TogglePin(poring);
  history.NoteText("Poring", kStartMs + 2);
  REQUIRE(history.entries().size() == 2);
  CHECK(history.entries()[0].serial == poring);
  CHECK(history.entries()[0].pinned);
  CHECK(history.entries()[0].repeats == 1);

  SECTION("collée à la tête, elle compte une répétition") {
    history.NoteText("Poring", kStartMs + 3);
    CHECK(history.entries()[0].repeats == 2);
  }
}

TEST_CASE("Presse-papiers : la capacité garde les épingles", "[app][clipboard]") {
  ClipboardHistory history;
  history.SetRecording(true);
  history.NoteText("épinglée", kStartMs);
  history.TogglePin(history.entries()[0].serial);
  for (std::size_t rank = 0; rank < kClipboardHistoryCapacity + 5; ++rank) {
    history.NoteText("copie " + std::to_string(rank), kStartMs + rank + 1);
  }
  CHECK(history.entries().size() == kClipboardHistoryCapacity);
  CHECK(history.entries().back().text == "épinglée");
  CHECK(history.entries().front().text == "copie " + std::to_string(kClipboardHistoryCapacity + 4));
}

TEST_CASE("Presse-papiers : tout oublier garde les épingles, éteindre non", "[app][clipboard]") {
  ClipboardHistory history;
  history.SetRecording(true);
  history.NoteText("a", kStartMs);
  history.NoteText("b", kStartMs);
  history.TogglePin(history.entries()[1].serial);
  history.ForgetUnpinned();
  REQUIRE(history.entries().size() == 1);
  CHECK(history.entries()[0].text == "a");
  history.SetRecording(false);
  CHECK(history.entries().empty());
  history.SetRecording(true);
  CHECK(history.entries().empty());
}

TEST_CASE("Presse-papiers : une image garde sa vignette et se décrit", "[app][clipboard]") {
  ClipboardHistory history;
  history.SetRecording(true);
  history.NotePicture(Filled(640, 320, 200), kStartMs);
  REQUIRE(history.entries().size() == 1);
  const moonclient::ClipboardEntry& entry = history.entries()[0];
  CHECK(entry.kind == ClipKind::kPicture);
  CHECK(entry.available());
  CHECK(entry.thumbnail.width == moonclient::kClipboardThumbnailLongestPx);
  CHECK(entry.thumbnail.height == moonclient::kClipboardThumbnailLongestPx / 2);
  CHECK(entry.thumbnail.pixels[0] == 200);
  CHECK_FALSE(entry.detail.empty());
}

TEST_CASE("Presse-papiers : le budget libère d'abord les plus anciennes", "[app][clipboard]") {
  ClipboardHistory history;
  history.SetRecording(true);
  // Trois images de 48 Mio dépassent le budget de 128 : la plus ancienne lâche.
  constexpr int kSidePx = 3547;
  history.NotePicture(Filled(kSidePx, kSidePx, 1), kStartMs);
  history.NotePicture(Filled(kSidePx, kSidePx, 2), kStartMs + 1);
  history.NotePicture(Filled(kSidePx, kSidePx, 3), kStartMs + 2);
  REQUIRE(history.entries().size() == 3);
  CHECK(history.entries()[0].available());
  CHECK(history.entries()[1].available());
  CHECK_FALSE(history.entries()[2].available());
  CHECK_FALSE(history.entries()[2].thumbnail.empty());
}

TEST_CASE("Presse-papiers : la vue dit l'âge et la ligne en cours", "[app][clipboard]") {
  ClipboardHistory history;
  history.SetRecording(true);
  history.NoteText("<ITEM>[Jellopy]<INFO>909</INFO></ITEM>", kStartMs);
  history.NoteText("Poring", kStartMs + 1000);
  history.LoseCurrent();
  const std::vector<ro::ui::ClipEntryView> rows = history.View(kStartMs + 61000);
  REQUIRE(rows.size() == 2);
  CHECK(rows[0].age_s == 60);
  CHECK(rows[1].age_s == 61);
  CHECK(rows[1].kind == ClipKind::kItem);
  CHECK_FALSE(rows[0].current);
}

TEST_CASE("Presse-papiers : une vignette garde les proportions", "[app][clipboard]") {
  const ro::formats::Image small = moonclient::ShrinkForThumbnail(Filled(100, 400, 7), 160);
  CHECK(small.width == 40);
  CHECK(small.height == 160);
  const ro::formats::Image kept = moonclient::ShrinkForThumbnail(Filled(20, 10, 7), 160);
  CHECK(kept.width == 20);
  CHECK(moonclient::ShrinkForThumbnail(ro::formats::Image(), 160).empty());
}

TEST_CASE("Presse-papiers : une ligne modifiée garde sa place et se reclasse", "[app][clipboard]") {
  ClipboardHistory history;
  history.SetRecording(true);
  history.NoteText("Poring", kStartMs);
  history.NoteText("Lunatic", kStartMs + 1);
  const std::uint32_t poring = history.entries()[1].serial;
  history.TogglePin(poring);
  history.Rewrite(poring, "https://moonlight.example/poring");
  REQUIRE(history.entries().size() == 2);
  CHECK(history.entries()[1].serial == poring);
  CHECK(history.entries()[1].text == "https://moonlight.example/poring");
  CHECK(history.entries()[1].kind == ClipKind::kWebAddress);
  CHECK(history.entries()[1].pinned);

  SECTION("une jumelle se fond dans la ligne modifiée") {
    history.Rewrite(poring, "Lunatic");
    REQUIRE(history.entries().size() == 1);
    CHECK(history.entries()[0].serial == poring);
    CHECK(history.entries()[0].pinned);
    CHECK(history.current_serial() == 0);
  }
  SECTION("un texte vide ne change rien") {
    history.Rewrite(poring, "");
    CHECK(history.entries()[1].text == "https://moonlight.example/poring");
  }
}

TEST_CASE("Presse-papiers : la capacité se règle entre ses bornes", "[app][clipboard]") {
  ClipboardHistory history;
  history.SetRecording(true);
  for (std::size_t rank = 0; rank < moonclient::kClipboardHistoryMostCapacity + 5; ++rank) {
    history.NoteText("copie " + std::to_string(rank), kStartMs + rank);
  }
  CHECK(history.entries().size() == kClipboardHistoryCapacity);
  history.SetCapacity(moonclient::kClipboardHistoryMostCapacity + 50);
  CHECK(history.capacity() == moonclient::kClipboardHistoryMostCapacity);
  history.SetCapacity(0);
  CHECK(history.capacity() == moonclient::kClipboardHistoryLeastCapacity);
  REQUIRE(history.entries().size() == moonclient::kClipboardHistoryLeastCapacity);
  CHECK(history.entries().front().text ==
        "copie " + std::to_string(moonclient::kClipboardHistoryMostCapacity + 4));
}

TEST_CASE("Presse-papiers : la reprise passe derrière la session, sans doublon",
          "[app][clipboard]") {
  ClipboardHistory history;
  history.SetRecording(true);
  history.NoteText("Poring", kStartMs);
  const std::vector<moonclient::SavedClip> saved = {
      {.text = "Lunatic", .pinned = true, .age_ms = 500},
      {.text = "Poring", .age_ms = 900},
      {.text = "", .age_ms = 0},
  };
  history.Restore(saved, kStartMs + 1000);
  REQUIRE(history.entries().size() == 2);
  CHECK(history.entries()[0].text == "Poring");
  CHECK(history.entries()[1].text == "Lunatic");
  CHECK(history.entries()[1].pinned);
  CHECK(history.entries()[1].noted_ms == kStartMs + 500);
  CHECK(history.current_serial() == history.entries()[0].serial);

  SECTION("ce qui se garde : les textes, la plus récente d'abord") {
    history.NotePicture(Filled(4, 4, 1), kStartMs + 1000);
    const std::vector<moonclient::SavedClip> kept = history.Saved(kStartMs + 2000);
    REQUIRE(kept.size() == 2);
    CHECK(kept[0].text == "Poring");
    CHECK(kept[0].age_ms == 2000);
    CHECK(kept[1].pinned);
  }
}
