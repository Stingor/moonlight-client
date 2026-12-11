// Le téléchargement en arrière-plan (ADR 0165) : une passe, sur un réseau
// factice et une installation temporaire. Les attentes du débit ne durent
// rien : on les compte.

#include "patcher/background_fetch.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stop_token>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/sha256.h"

#include "fake_patch_fetcher.h"
#include "patcher/archive_replacement.h"
#include "patcher/background_manifest.h"
#include "support/temp_directory.h"

using moonclient::patcher::BackgroundFile;
using moonclient::patcher::BackgroundPassOutcome;
using moonclient::patcher::BackgroundPathsOf;
using moonclient::patcher::PaceDelay;
using moonclient::patcher::PatchRunSettings;
using moonclient::patcher::ReadBackgroundNote;
using moonclient::patcher::RunBackgroundPass;
using moonclient::patcher::WriteBackgroundNote;
using ro::test_support::TempDirectory;
using std::chrono::milliseconds;

namespace {

constexpr const char* kManifestUrl = "https://patchs.example/moonpatcher/manifest.php";
constexpr const char* kBackgroundManifestUrl =
    "https://patchs.example/moonpatcher/manifest.php?fond=1";
constexpr const char* kMoonUrl = "https://patchs.example/moonpatcher/fond/data.moon";
constexpr const char* kDefaultGrf = "moonlight.grf";

[[nodiscard]] std::string Sha256Of(const std::string& bytes) {
  return ro::core::Sha256::ToHex(ro::core::Sha256::Hash(
      std::span(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size())));
}

[[nodiscard]] std::string ReadFile(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  std::ostringstream all;
  all << file.rdbuf();
  return all.str();
}

// Une installation, et un serveur qui publie `data.moon` en arrière-plan.
struct Server {
  TempDirectory install;
  moonclient::test_support::FakePatchFetcher fetcher;
  std::string archive = std::string(4096, 'x') + "fin de l'archive";
  milliseconds longest_pause{0};

  Server() { Publish(archive); }

  [[nodiscard]] BackgroundFile Published() const {
    return BackgroundFile{
        "data.moon", archive.size(), Sha256Of(archive), {"data-2025-07-16.grf", "data.grf"}};
  }

  void Publish(const std::string& content) {
    archive = content;
    fetcher.served[kBackgroundManifestUrl] =
        "moonclient-background 1\n" + moonclient::patcher::FormatBackgroundLine(Published()) + "\n";
    fetcher.served[kMoonUrl] = content;
  }

  [[nodiscard]] PatchRunSettings Settings() const {
    PatchRunSettings settings;
    settings.config.mirrors.push_back({.name = "essai",
                                       .list_url = "https://patchs.example/plist.txt",
                                       .archive_url = "https://patchs.example/data/",
                                       .manifest_url = kManifestUrl,
                                       .files_url = "https://patchs.example/files/"});
    settings.config.default_grf = kDefaultGrf;
    settings.install_root = install.path();
    return settings;
  }

  [[nodiscard]] ro::core::Result<BackgroundPassOutcome> Pass() {
    fetcher.requested.clear();
    fetcher.resumed_from.clear();
    return RunBackgroundPass(
        Settings(), fetcher,
        [this](milliseconds duration, std::stop_token /*stop*/) {
          longest_pause = std::max(longest_pause, duration);
        },
        std::stop_token());
  }

  [[nodiscard]] moonclient::patcher::BackgroundPaths Paths() const {
    return BackgroundPathsOf(install.path(), "data.moon");
  }
};

}  // namespace

TEST_CASE("Arrière-plan : une archive se télécharge et attend le lancement, avec sa fiche",
          "[app][patcher][background]") {
  Server server;
  const auto pass = server.Pass();
  REQUIRE(pass.has_value());
  CHECK(pass->ready == 1);
  CHECK(pass->in_place == 0);
  CHECK(ReadFile(server.Paths().ready) == server.archive);
  CHECK(ReadBackgroundNote(server.Paths().ready_note, kDefaultGrf) == server.Published());
  CHECK_FALSE(std::filesystem::exists(server.Paths().partial));
  CHECK_FALSE(std::filesystem::exists(server.Paths().partial_note));
  // ⚠ RIEN N'EST MIS EN PLACE PENDANT LA PARTIE.
  CHECK_FALSE(std::filesystem::exists(server.install.path() / "data.moon"));

  // Une seconde passe ne retélécharge rien.
  REQUIRE(server.Pass().has_value());
  CHECK(server.fetcher.resumed_from.empty());
}

TEST_CASE("Arrière-plan : une connexion perdue se reprend là où elle s'est arrêtée",
          "[app][patcher][background]") {
  Server server;
  server.fetcher.cut_after_bytes = 1000;
  CHECK_FALSE(server.Pass().has_value());
  CHECK(std::filesystem::file_size(server.Paths().partial) == 1000);

  server.fetcher.cut_after_bytes = 0;
  const auto pass = server.Pass();
  REQUIRE(pass.has_value());
  CHECK(server.fetcher.resumed_from == std::vector<std::uint64_t>{1000});
  CHECK(ReadFile(server.Paths().ready) == server.archive);
}

TEST_CASE("Arrière-plan : un serveur qui ignore la reprise renvoie tout, et c'est juste",
          "[app][patcher][background]") {
  Server server;
  server.fetcher.cut_after_bytes = 1000;
  CHECK_FALSE(server.Pass().has_value());
  server.fetcher.cut_after_bytes = 0;
  server.fetcher.ignores_range = true;
  REQUIRE(server.Pass().has_value());
  CHECK(ReadFile(server.Paths().ready) == server.archive);
}

TEST_CASE("Arrière-plan : un partiel d'une autre empreinte repart de zéro",
          "[app][patcher][background]") {
  Server server;
  server.fetcher.cut_after_bytes = 1000;
  CHECK_FALSE(server.Pass().has_value());
  server.fetcher.cut_after_bytes = 0;
  // La même taille : seule l'empreinte dit que ce n'est plus la même archive.
  server.Publish(std::string(server.archive.size(), 'y'));
  REQUIRE(server.Pass().has_value());
  CHECK(server.fetcher.resumed_from == std::vector<std::uint64_t>{0});
  CHECK(ReadFile(server.Paths().ready) == server.archive);
}

TEST_CASE("Arrière-plan : une archive reçue qui ne correspond pas au manifeste n'est pas gardée",
          "[app][patcher][background]") {
  Server server;
  server.fetcher.served[kMoonUrl] = std::string(server.archive.size(), 'z');
  CHECK_FALSE(server.Pass().has_value());
  CHECK_FALSE(std::filesystem::exists(server.Paths().ready));
  CHECK_FALSE(std::filesystem::exists(server.Paths().partial));
}

TEST_CASE("Arrière-plan : une archive déjà en place n'est pas téléchargée",
          "[app][patcher][background]") {
  Server server;
  server.install.WriteText("data.moon", server.archive);
  const auto pass = server.Pass();
  REQUIRE(pass.has_value());
  CHECK(pass->in_place == 1);
  CHECK(server.fetcher.resumed_from.empty());

  // Une archive en place qui diffère du manifeste se télécharge à côté. Sa
  // date change : l'empreinte retenue ne vaut plus.
  const std::filesystem::path in_place = server.install.path() / "data.moon";
  const auto written_before = std::filesystem::last_write_time(in_place);
  server.install.WriteText("data.moon", std::string(server.archive.size(), 'w'));
  std::filesystem::last_write_time(in_place, written_before + std::chrono::hours(1));
  const auto again = server.Pass();
  REQUIRE(again.has_value());
  CHECK(again->ready == 1);
  CHECK(ReadFile(server.install.path() / "data.moon") == std::string(server.archive.size(), 'w'));
}

TEST_CASE("Arrière-plan : une archive prête qui n'est plus celle du manifeste se retélécharge",
          "[app][patcher][background]") {
  Server server;
  REQUIRE(server.Pass().has_value());
  server.Publish(std::string(2000, 'v'));
  REQUIRE(server.Pass().has_value());
  CHECK(server.fetcher.resumed_from == std::vector<std::uint64_t>{0});
  CHECK(ReadFile(server.Paths().ready) == server.archive);
  CHECK(ReadBackgroundNote(server.Paths().ready_note, kDefaultGrf) == server.Published());
}

TEST_CASE("Arrière-plan : un serveur qui ne connaît pas l'arrière-plan n'a rien à donner",
          "[app][patcher][background]") {
  Server server;
  server.fetcher.served[kBackgroundManifestUrl] = "moonclient-mirror 1\n";
  const auto pass = server.Pass();
  REQUIRE(pass.has_value());
  CHECK(pass->ready == 0);
  CHECK(server.fetcher.resumed_from.empty());
}

TEST_CASE("Arrière-plan : le débit bridé fait attendre le téléchargement",
          "[app][patcher][background]") {
  // Un Kio/s : l'archive de quatre Kio doit prendre quatre secondes.
  constexpr milliseconds kExpectedAtLeast{3000};
  Server server;
  PatchRunSettings settings = server.Settings();
  settings.config.background_kib_per_second = 1;
  milliseconds longest{0};
  REQUIRE(RunBackgroundPass(
              settings, server.fetcher,
              [&longest](milliseconds duration, std::stop_token /*stop*/) {
                longest = std::max(longest, duration);
              },
              std::stop_token())
              .has_value());
  CHECK(longest >= kExpectedAtLeast);
}

TEST_CASE("Arrière-plan : l'attente tient le débit, et ne rattrape pas le retard",
          "[app][patcher][background]") {
  constexpr std::uint64_t kBytesPerSecond = 1000;
  CHECK(PaceDelay(2000, milliseconds(500), kBytesPerSecond) == milliseconds(1500));
  CHECK(PaceDelay(2000, milliseconds(2000), kBytesPerSecond) == milliseconds(0));
  CHECK(PaceDelay(2000, milliseconds(5000), kBytesPerSecond) == milliseconds(0));
  CHECK(PaceDelay(2000, milliseconds(0), 0) == milliseconds(0));
}
