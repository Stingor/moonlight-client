// L'HISTORIQUE GARDÉ D'UNE SESSION À L'AUTRE : le fichier fait l'aller-retour,
// l'âge voyage en heure murale, et un fichier illisible ne fait rien perdre
// d'autre que lui-même.

#include "capture/clipboard_history_file.h"

#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using moonclient::FormatClipboardHistory;
using moonclient::ParseClipboardHistory;
using moonclient::SavedClip;

namespace {

constexpr std::int64_t kNowUnixS = 1'790'000'000;

}  // namespace

TEST_CASE("Historique gardé : le fichier fait l'aller-retour", "[app][clipboard]") {
  const std::vector<SavedClip> saved = {
      {.text = "<ITEM>[Jellopy]<INFO>909</INFO></ITEM>", .pinned = true, .age_ms = 60'000},
      {.text = "ligne une\nligne deux : « deux-points »", .age_ms = 0},
  };
  const std::string body = FormatClipboardHistory(saved, kNowUnixS);
  CHECK(ParseClipboardHistory(body, kNowUnixS) == saved);

  // Relu une heure plus tard, chaque copie a vieilli d'autant.
  const std::vector<SavedClip> later = ParseClipboardHistory(body, kNowUnixS + 3600);
  REQUIRE(later.size() == 2);
  CHECK(later[0].age_ms == 3'660'000);
}

TEST_CASE("Historique gardé : un fichier illisible rend une mémoire vide", "[app][clipboard]") {
  CHECK(ParseClipboardHistory("", kNowUnixS).empty());
  CHECK(ParseClipboardHistory("copies: [ouvert", kNowUnixS).empty());
  CHECK(ParseClipboardHistory("version: 9\ncopies:\n  - text: a\n", kNowUnixS).empty());
  // Une heure à venir se lit « à l'instant », et une copie sans texte saute.
  const std::vector<SavedClip> read = ParseClipboardHistory(
      "version: 1\ncopies:\n  - text: a\n    copied_at: 1790009999\n  - pinned: true\n", kNowUnixS);
  REQUIRE(read.size() == 1);
  CHECK(read[0].age_ms == 0);
}
