// Le dossier GRF : ce que le serveur y dépose se range dans la GRF, ce qu'il
// déclare retiré en sort, et seulement ce qui diffère se télécharge — sur un
// réseau factice et une installation temporaire.

#include "patcher/grf_folder_sync.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stop_token>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/sha256.h"
#include "ro/formats/grf.h"

#include "fake_patch_fetcher.h"
#include "patcher/grf_folder_manifest.h"
#include "patcher/patch_run.h"
#include "support/grf_builder.h"
#include "support/temp_directory.h"
#include "support/thor_builder.h"

using moonclient::patcher::GrfFolderFileUrl;
using moonclient::patcher::GrfFolderManifestUrl;
using moonclient::patcher::GrfFolderOutcome;
using moonclient::patcher::PatchProgress;
using moonclient::patcher::PatchProgressBoard;
using moonclient::patcher::PatchRunSettings;
using moonclient::patcher::SyncGrfFolder;
using ro::test_support::Bytes;
using ro::test_support::TempDirectory;

namespace {

constexpr const char* kListUrl = "https://patchs.example/plist.txt";
constexpr const char* kArchiveUrl = "https://patchs.example/data/";
constexpr const char* kManifestUrl = "https://patchs.example/manifest.php";
constexpr const char* kFilesUrl = "https://patchs.example/files/";
constexpr const char* kGrfName = "moonlight.grf";

[[nodiscard]] std::string Sha256Of(const std::string& bytes) {
  return ro::core::Sha256::ToHex(ro::core::Sha256::Hash(
      std::span(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size())));
}

[[nodiscard]] std::string AsText(const std::vector<std::uint8_t>& bytes) {
  return {bytes.begin(), bytes.end()};
}

[[nodiscard]] std::string ReadDisk(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  std::ostringstream all;
  all << file.rdbuf();
  return all.str();
}

// Une installation avec sa GRF, et un dossier GRF dont on choisit ce qu'il
// publie.
struct GrfFolder {
  TempDirectory install;
  moonclient::test_support::FakePatchFetcher fetcher;
  std::string manifest = "moonclient-grf 1\n";
  bool create_grf = false;

  GrfFolder() {
    install.WriteFile(kGrfName, ro::test_support::BuildGrf({
                                    {"data\\garde.txt", Bytes("garde")},
                                    {"data\\remplace.txt", Bytes("ancien")},
                                    {"data\\retire.txt", Bytes("à retirer")},
                                }));
  }

  void Publish(const std::string& relative_path, const std::string& content) {
    manifest +=
        Sha256Of(content) + " " + std::to_string(content.size()) + " " + relative_path + "\n";
    fetcher.served[GrfFolderFileUrl(kManifestUrl, relative_path)] = content;
  }

  void Remove(const std::string& relative_path) { manifest += "- " + relative_path + "\n"; }

  [[nodiscard]] PatchRunSettings Settings() const {
    PatchRunSettings settings;
    settings.config.mirrors.push_back({.name = "essai",
                                       .list_url = kListUrl,
                                       .archive_url = kArchiveUrl,
                                       .manifest_url = kManifestUrl,
                                       .files_url = kFilesUrl});
    settings.config.default_grf = kGrfName;
    settings.config.create_grf = create_grf;
    settings.install_root = install.path();
    return settings;
  }

  [[nodiscard]] ro::core::Result<GrfFolderOutcome> Sync() {
    fetcher.served[GrfFolderManifestUrl(kManifestUrl)] = manifest;
    fetcher.requested.clear();
    PatchProgressBoard board;
    PatchProgress progress;
    return SyncGrfFolder(Settings(), fetcher, board, progress, std::stop_token());
  }

  [[nodiscard]] bool Requested(const std::string& relative_path) const {
    return std::ranges::count(fetcher.requested, GrfFolderFileUrl(kManifestUrl, relative_path)) > 0;
  }

  [[nodiscard]] ro::formats::GrfArchive Archive() const {
    auto archive = ro::formats::GrfArchive::OpenFile(install.path() / kGrfName);
    REQUIRE(archive.has_value());
    return std::move(*archive);
  }

  [[nodiscard]] std::string Text(const std::string& grf_path) const {
    auto archive = Archive();
    auto content = archive.Read(grf_path);
    REQUIRE(content.has_value());
    return AsText(*content);
  }
};

}  // namespace

TEST_CASE("Dossier GRF : ranger, remplacer, retirer, et garder le reste",
          "[app][patcher][grf_folder]") {
  GrfFolder folder;
  folder.Publish("data/ajout.txt", "ajouté");
  folder.Publish("data/Remplace.txt", "nouveau");
  folder.Remove("data/retire.txt");
  folder.Remove("data/jamais.txt");
  const auto outcome = folder.Sync();
  REQUIRE(outcome.has_value());
  CHECK(outcome->packed_files == 2);
  CHECK(outcome->removed_files == 1);
  CHECK(folder.Text("data\\garde.txt") == "garde");
  CHECK(folder.Text("data\\ajout.txt") == "ajouté");
  CHECK(folder.Text("data\\remplace.txt") == "nouveau");
  CHECK_FALSE(folder.Archive().Contains("data\\retire.txt"));
  // Les fichiers reçus ne restent pas.
  CHECK_FALSE(std::filesystem::exists(folder.install.path() /
                                      moonclient::patcher::kDownloadFolderName / "grf"));
}

TEST_CASE("Dossier GRF : une GRF à jour ne télécharge ni ne réécrit rien",
          "[app][patcher][grf_folder]") {
  GrfFolder folder;
  folder.Publish("data/ajout.txt", "ajouté");
  folder.Remove("data/retire.txt");
  REQUIRE(folder.Sync().has_value());
  const auto written = std::filesystem::last_write_time(folder.install.path() / kGrfName);

  const auto again = folder.Sync();
  REQUIRE(again.has_value());
  CHECK(again->packed_files == 0);
  CHECK(again->removed_files == 0);
  CHECK_FALSE(folder.Requested("data/ajout.txt"));
  CHECK(std::filesystem::last_write_time(folder.install.path() / kGrfName) == written);
}

TEST_CASE("Dossier GRF : un fichier que la GRF porte déjà ne se télécharge pas, même sans cache",
          "[app][patcher][grf_folder]") {
  GrfFolder folder;
  folder.Publish("data/garde.txt", "garde");
  const auto outcome = folder.Sync();
  REQUIRE(outcome.has_value());
  CHECK(outcome->packed_files == 0);
  CHECK_FALSE(folder.Requested("data/garde.txt"));
  CHECK(std::filesystem::exists(folder.install.path() /
                                moonclient::patcher::kGrfFolderCacheFileName));
}

TEST_CASE("Dossier GRF : une GRF réécrite par ailleurs se revérifie, et se corrige",
          "[app][patcher][grf_folder]") {
  GrfFolder folder;
  folder.Publish("data/ajout.txt", "ajouté");
  REQUIRE(folder.Sync().has_value());
  // Une chaîne THOR, par exemple, remet une autre version du fichier. De la
  // MÊME taille : seule l'empreinte la distingue.
  const std::string other_version = "AJOUTE!";
  REQUIRE(other_version.size() == std::string("ajouté").size());
  folder.install.WriteFile(kGrfName,
                           ro::test_support::BuildGrf({{"data\\ajout.txt", Bytes(other_version)}}));
  const auto outcome = folder.Sync();
  REQUIRE(outcome.has_value());
  CHECK(outcome->packed_files == 1);
  CHECK(folder.Requested("data/ajout.txt"));
  CHECK(folder.Text("data\\ajout.txt") == "ajouté");
}

TEST_CASE("Dossier GRF : un fichier reçu qui ne correspond pas laisse la GRF intacte",
          "[app][patcher][grf_folder]") {
  GrfFolder folder;
  folder.Publish("data/ajout.txt", "ajouté");
  folder.Remove("data/retire.txt");
  folder.fetcher.served[GrfFolderFileUrl(kManifestUrl, "data/ajout.txt")] = "autre chose";
  const auto before = ReadDisk(folder.install.path() / kGrfName);
  const auto outcome = folder.Sync();
  REQUIRE_FALSE(outcome.has_value());
  CHECK(outcome.error().detail.find("data/ajout.txt") != std::string::npos);
  CHECK(ReadDisk(folder.install.path() / kGrfName) == before);
}

TEST_CASE("Dossier GRF : une GRF absente ne se crée que sous create_grf",
          "[app][patcher][grf_folder]") {
  GrfFolder folder;
  std::filesystem::remove(folder.install.path() / kGrfName);
  folder.Publish("data/ajout.txt", "ajouté");
  CHECK_FALSE(folder.Sync().has_value());
  CHECK_FALSE(std::filesystem::exists(folder.install.path() / kGrfName));

  folder.create_grf = true;
  REQUIRE(folder.Sync().has_value());
  CHECK(folder.Text("data\\ajout.txt") == "ajouté");
}

TEST_CASE("Dossier GRF : un serveur qui ne le connaît pas ne fait rien",
          "[app][patcher][grf_folder]") {
  GrfFolder folder;
  folder.manifest = "moonclient-mirror 1\n";
  const auto before = ReadDisk(folder.install.path() / kGrfName);
  const auto outcome = folder.Sync();
  REQUIRE(outcome.has_value());
  CHECK(outcome->packed_files == 0);
  CHECK(ReadDisk(folder.install.path() / kGrfName) == before);
}

TEST_CASE("Dossier GRF : un manifeste illisible arrête la mise à jour",
          "[app][patcher][grf_folder]") {
  GrfFolder folder;
  folder.manifest += "pas une ligne\n";
  CHECK_FALSE(folder.Sync().has_value());
}

TEST_CASE("Dossier GRF : le guet voit un fichier nouveau sans rien ouvrir, et se tait à jour",
          "[app][patcher][grf_folder][update_watch]") {
  GrfFolder folder;
  folder.Publish("data/ajout.txt", "ajouté");
  folder.Remove("data/retire.txt");
  REQUIRE(folder.Sync().has_value());
  auto entries = moonclient::patcher::ParseGrfFolderManifest(folder.manifest);
  REQUIRE(entries.has_value());
  CHECK_FALSE(moonclient::patcher::GrfFolderHasNewer(*entries, folder.Settings()));

  folder.Publish("data/encore.txt", "encore");
  entries = moonclient::patcher::ParseGrfFolderManifest(folder.manifest);
  REQUIRE(entries.has_value());
  CHECK(moonclient::patcher::GrfFolderHasNewer(*entries, folder.Settings()));

  folder.manifest += "- data/garde.txt\n";
  REQUIRE(folder.Sync().has_value());
  entries = moonclient::patcher::ParseGrfFolderManifest(folder.manifest);
  REQUIRE(entries.has_value());
  CHECK_FALSE(moonclient::patcher::GrfFolderHasNewer(*entries, folder.Settings()));
}

TEST_CASE("Dossier GRF : dans la marche, il passe après la chaîne et l'emporte sur elle",
          "[app][patcher][grf_folder][run]") {
  GrfFolder folder;
  const auto thor = ro::test_support::BuildThor({{"data\\garde.txt", Bytes("de la chaîne")}});
  folder.fetcher.served[kListUrl] = "0 0-grf.thor\n";
  folder.fetcher.served[std::string(kArchiveUrl) + "0-grf.thor"] = AsText(thor);
  folder.fetcher.served[kManifestUrl] = "moonclient-mirror 1\n";
  folder.Publish("data/garde.txt", "du dossier");
  folder.fetcher.served[GrfFolderManifestUrl(kManifestUrl)] = folder.manifest;
  PatchProgressBoard board;
  const auto outcome =
      moonclient::patcher::RunPatches(folder.Settings(), folder.fetcher, board, std::stop_token());
  REQUIRE(outcome.has_value());
  CHECK(outcome->applied_patches == 1);
  CHECK(outcome->grf_packed_files == 1);
  CHECK(folder.Text("data\\garde.txt") == "du dossier");
}
