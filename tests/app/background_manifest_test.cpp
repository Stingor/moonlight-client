// Le manifeste d'arrière-plan (ADR 0165) : ce qu'il publie, ce qu'il refuse,
// et où se trouvent ses archives.

#include "patcher/background_manifest.h"

#include <string>

#include <catch2/catch_test_macros.hpp>

using moonclient::patcher::BackgroundFile;
using moonclient::patcher::BackgroundFileUrl;
using moonclient::patcher::BackgroundManifestUrl;
using moonclient::patcher::FormatBackgroundLine;
using moonclient::patcher::IsPlainArchiveName;
using moonclient::patcher::ParseBackgroundLine;
using moonclient::patcher::ParseBackgroundManifest;

namespace {

constexpr const char* kDefaultGrf = "moonlight.grf";
const std::string kSha(64, 'a');
const std::string kOtherSha(64, 'b');

}  // namespace

TEST_CASE("Arrière-plan : le manifeste publie chaque archive et ce qu'elle remplace",
          "[app][patcher][background]") {
  const auto files = ParseBackgroundManifest("moonclient-background 1\r\n" + kSha +
                                                 " 3485417201 data.moon data.grf "
                                                 "data-2025-07-16.grf\r\n\n" +
                                                 kOtherSha + " 12 seul.moon\n",
                                             kDefaultGrf);
  REQUIRE(files.has_value());
  REQUIRE(files->size() == 2);
  CHECK((*files)[0] ==
        BackgroundFile{"data.moon", 3485417201ULL, kSha, {"data.grf", "data-2025-07-16.grf"}});
  CHECK((*files)[1] == BackgroundFile{"seul.moon", 12, kOtherSha, {}});
  CHECK(FormatBackgroundLine((*files)[0]) ==
        kSha + " 3485417201 data.moon data.grf data-2025-07-16.grf");
  CHECK(ParseBackgroundLine(FormatBackgroundLine((*files)[0]), kDefaultGrf) == (*files)[0]);
}

TEST_CASE("Arrière-plan : un manifeste d'un autre genre ou vide est refusé",
          "[app][patcher][background]") {
  CHECK_FALSE(ParseBackgroundManifest("moonclient-mirror 1\n", kDefaultGrf).has_value());
  CHECK_FALSE(ParseBackgroundManifest("", kDefaultGrf).has_value());
  CHECK(ParseBackgroundManifest("moonclient-background 1\n", kDefaultGrf)->empty());
}

TEST_CASE("Arrière-plan : une ligne mal formée refuse tout le manifeste",
          "[app][patcher][background]") {
  const std::string header = "moonclient-background 1\n";
  const std::string good = kSha + " 5 bon.moon\n";
  for (const std::string& bad : {
           std::string("zz 5 data.moon"),
           std::string(64, 'A') + " 5 data.moon",
           kSha + " cinq data.moon",
           kSha + " 5",
           kSha + "  5 data.moon",
           kSha + " 5 data.moon ",
           kSha + " 5 ../data.moon",
           kSha + " 5 sous/data.moon",
           kSha + " 5 .cache",
           kSha + " 5 moonclient-patch.moon",
           kSha + " 5 moonclient.yml",
           kSha + " 5 MoonClient.exe",
           kSha + " 5 zstd.dll",
           kSha + " 5 data.moon moonclient.yml",
           kSha + " 5 data.moon data.moon",
           kSha + " 5 data.moon DATA.MOON",
           kSha + " 5 data.moon data.grf DATA.grf",
           kSha + " 5 data.moon ../data.grf",
       }) {
    INFO(bad);
    CHECK_FALSE(ParseBackgroundManifest(header + good + bad + "\n", kDefaultGrf).has_value());
  }
}

TEST_CASE("Arrière-plan : l'archive que la chaîne enrichit ne se remplace jamais",
          "[app][patcher][background]") {
  const std::string header = "moonclient-background 1\n";
  CHECK_FALSE(ParseBackgroundManifest(header + kSha + " 5 data.moon Moonlight.GRF\n", kDefaultGrf)
                  .has_value());
  CHECK_FALSE(
      ParseBackgroundManifest(header + kSha + " 5 moonlight.grf\n", kDefaultGrf).has_value());
}

TEST_CASE("Arrière-plan : une archive publiée deux fois, à la casse près, est refusée",
          "[app][patcher][background]") {
  CHECK_FALSE(ParseBackgroundManifest("moonclient-background 1\n" + kSha + " 5 data.moon\n" +
                                          kOtherSha + " 6 Data.Moon\n",
                                      kDefaultGrf)
                  .has_value());
}

TEST_CASE("Arrière-plan : un nom sûr est une archive, en un seul segment de caractères simples",
          "[app][patcher][background]") {
  CHECK(IsPlainArchiveName("data-2025-07-16.grf"));
  CHECK(IsPlainArchiveName("Data_2.MOON"));
  CHECK_FALSE(IsPlainArchiveName(""));
  CHECK_FALSE(IsPlainArchiveName(".grf"));
  CHECK_FALSE(IsPlainArchiveName("data.moon.part"));
  CHECK_FALSE(IsPlainArchiveName("a b"));
  CHECK_FALSE(IsPlainArchiveName("a\\b"));
  CHECK_FALSE(IsPlainArchiveName("c:x"));
  CHECK_FALSE(
      IsPlainArchiveName("donn\xC3\xA9"
                         "es.grf"));
}

TEST_CASE("Arrière-plan : le manifeste et les archives se trouvent à côté du manifeste du miroir",
          "[app][patcher][background]") {
  CHECK(BackgroundManifestUrl("https://srv.example/moonpatcher/manifest.php") ==
        "https://srv.example/moonpatcher/manifest.php?fond=1");
  CHECK(BackgroundManifestUrl("https://srv.example/manifest.php?route=linux") ==
        "https://srv.example/manifest.php?route=linux&fond=1");
  CHECK(BackgroundFileUrl("https://srv.example/moonpatcher/manifest.php?route=linux",
                          "data.moon") == "https://srv.example/moonpatcher/fond/data.moon");
}
