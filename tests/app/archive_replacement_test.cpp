// Le remplacement d'archives (ADR 0165) : la liste montée, la mise en place
// d'une archive reçue en arrière-plan, et l'effacement de celles qu'elle
// remplace — sur une installation temporaire.

#include "patcher/archive_replacement.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/sha256.h"

#include "patcher/patch_run.h"
#include "support/grf_builder.h"
#include "support/moon_builder.h"
#include "support/temp_directory.h"

using moonclient::patcher::ArchiveReplacement;
using moonclient::patcher::ArchivesToMount;
using moonclient::patcher::BackgroundFile;
using moonclient::patcher::BackgroundPathsOf;
using moonclient::patcher::ConfigWithArchivesReplaced;
using moonclient::patcher::FormatReplacementRegistry;
using moonclient::patcher::InstallReadyArchives;
using moonclient::patcher::IsReplacedArchive;
using moonclient::patcher::kReplacementRegistryFileName;
using moonclient::patcher::ParseReplacementRegistry;
using moonclient::patcher::ReadReplacementRegistry;
using moonclient::patcher::RemoveReplacedArchives;
using moonclient::patcher::ReplacementRegistry;
using moonclient::patcher::ReplacementsInForce;
using moonclient::patcher::RewriteConfiguredArchives;
using moonclient::patcher::WriteBackgroundNote;
using ro::test_support::Bytes;
using ro::test_support::TempDirectory;

namespace {

constexpr const char* kDefaultGrf = "moonlight.grf";

using Names = std::vector<std::string>;

const ReplacementRegistry kMoonReplacesBoth = {
    ArchiveReplacement{"data.moon", {"data-2025-07-16.grf", "data.grf"}}};

[[nodiscard]] std::string ReadFile(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  std::ostringstream all;
  all << file.rdbuf();
  return all.str();
}

[[nodiscard]] std::vector<std::uint8_t> SmallMoon(std::string_view content) {
  return ro::test_support::PackMoonFiles({{"data\\a.txt", Bytes(content)}});
}

// Une archive reçue en arrière-plan qui attend le lancement : le fichier
// `.ready` et sa fiche.
void LeaveReady(const TempDirectory& install, const std::string& name,
                const std::vector<std::uint8_t>& bytes, const Names& replaced) {
  const auto paths = BackgroundPathsOf(install.path(), name);
  std::filesystem::create_directories(paths.ready.parent_path());
  install.WriteFile(std::filesystem::relative(paths.ready, install.path()), bytes);
  const std::string sha = ro::core::Sha256::ToHex(ro::core::Sha256::Hash(bytes));
  REQUIRE(WriteBackgroundNote(paths.ready_note, BackgroundFile{name, bytes.size(), sha, replaced})
              .has_value());
}

}  // namespace

TEST_CASE("Remplacement : l'archive nouvelle prend la place de la première remplacée",
          "[app][patcher][background]") {
  CHECK(ArchivesToMount({"moonlight.grf", "data-2025-07-16.grf", "data.grf"}, kMoonReplacesBoth) ==
        Names{"moonlight.grf", "data.moon"});
  CHECK(ArchivesToMount({"moonlight.grf", "DATA.GRF", "extra.grf"}, kMoonReplacesBoth) ==
        Names{"moonlight.grf", "data.moon", "extra.grf"});
}

TEST_CASE(
    "Remplacement : une liste qui nomme déjà l'archive nouvelle ne fait que perdre les "
    "remplacées",
    "[app][patcher][background]") {
  CHECK(ArchivesToMount({"moonlight.grf", "data.grf", "Data.Moon"}, kMoonReplacesBoth) ==
        Names{"moonlight.grf", "Data.Moon"});
  CHECK(ArchivesToMount({"moonlight.grf", "data.moon"}, kMoonReplacesBoth) ==
        Names{"moonlight.grf", "data.moon"});
}

TEST_CASE("Remplacement : une liste qui ne nomme aucune remplacée ne change pas",
          "[app][patcher][background]") {
  CHECK(ArchivesToMount({"moonlight.grf", "autre.grf"}, kMoonReplacesBoth) ==
        Names{"moonlight.grf", "autre.grf"});
  CHECK(ArchivesToMount({"moonlight.grf", "data.grf"}, {}) == Names{"moonlight.grf", "data.grf"});
}

TEST_CASE("Remplacement : le registre ignore une ligne illisible", "[app][patcher][background]") {
  const ReplacementRegistry registry = ParseReplacementRegistry(
      "data.moon data-2025-07-16.grf data.grf\r\nseul.moon\n../x.moon data.grf\n"
      "data.moon MoonClient.exe\n\nb.moon a.grf\n");
  REQUIRE(registry.size() == 2);
  CHECK(registry[0] == kMoonReplacesBoth[0]);
  CHECK(registry[1] == ArchiveReplacement{"b.moon", {"a.grf"}});
  CHECK(ParseReplacementRegistry(FormatReplacementRegistry(registry)) == registry);
  CHECK(IsReplacedArchive(registry, "A.GRF"));
  CHECK_FALSE(IsReplacedArchive(registry, "b.moon"));
}

TEST_CASE(
    "Remplacement : une archive prête prend sa place, entre au registre, et fait effacer "
    "celles qu'elle remplace",
    "[app][patcher][background]") {
  TempDirectory install;
  install.WriteText("data.grf", "ancien");
  install.WriteText("data-2025-07-16.grf", "ancien aussi");
  install.WriteFile(kDefaultGrf, ro::test_support::BuildGrf({{"data\\b.txt", Bytes("b")}}));
  const std::vector<std::uint8_t> moon = SmallMoon("nouveau");
  LeaveReady(install, "data.moon", moon, {"data-2025-07-16.grf", "data.grf"});

  CHECK(InstallReadyArchives(install.path(), kDefaultGrf) == 1);
  CHECK(ReadFile(install.path() / "data.moon") == std::string(moon.begin(), moon.end()));
  const auto paths = BackgroundPathsOf(install.path(), "data.moon");
  CHECK_FALSE(std::filesystem::exists(paths.ready));
  CHECK_FALSE(std::filesystem::exists(paths.ready_note));
  CHECK(ReadReplacementRegistry(install.path()) == kMoonReplacesBoth);

  RemoveReplacedArchives(install.path(), ReadReplacementRegistry(install.path()));
  CHECK_FALSE(std::filesystem::exists(install.path() / "data.grf"));
  CHECK_FALSE(std::filesystem::exists(install.path() / "data-2025-07-16.grf"));
  CHECK(std::filesystem::exists(install.path() / kDefaultGrf));
}

TEST_CASE("Remplacement : une archive prête qui ne s'ouvre pas s'efface sans rien toucher",
          "[app][patcher][background]") {
  TempDirectory install;
  install.WriteText("data.grf", "ancien");
  install.WriteText("data.moon", "la version d'avant");
  LeaveReady(install, "data.moon", Bytes("ce n'est pas une archive"), {"data.grf"});

  CHECK(InstallReadyArchives(install.path(), kDefaultGrf) == 0);
  CHECK(ReadFile(install.path() / "data.moon") == "la version d'avant");
  CHECK_FALSE(std::filesystem::exists(BackgroundPathsOf(install.path(), "data.moon").ready));
  CHECK_FALSE(std::filesystem::exists(install.path() / kReplacementRegistryFileName));
  CHECK(std::filesystem::exists(install.path() / "data.grf"));
}

TEST_CASE("Remplacement : une archive prête d'une autre taille que sa fiche s'efface",
          "[app][patcher][background]") {
  TempDirectory install;
  const std::vector<std::uint8_t> moon = SmallMoon("nouveau");
  LeaveReady(install, "data.moon", moon, {"data.grf"});
  const auto paths = BackgroundPathsOf(install.path(), "data.moon");
  const std::vector<std::uint8_t> other = SmallMoon("une autre archive, plus longue");
  REQUIRE(other.size() != moon.size());
  install.WriteFile(std::filesystem::relative(paths.ready, install.path()), other);

  CHECK(InstallReadyArchives(install.path(), kDefaultGrf) == 0);
  CHECK_FALSE(std::filesystem::exists(install.path() / "data.moon"));
  CHECK_FALSE(std::filesystem::exists(paths.ready));
}

TEST_CASE(
    "Remplacement : rien ne s'efface ni ne se substitue tant que l'archive qui remplace "
    "n'est pas là",
    "[app][patcher][background]") {
  TempDirectory install;
  install.WriteText("data.grf", "seule copie des données");
  install.WriteText(std::string(kReplacementRegistryFileName),
                    FormatReplacementRegistry(kMoonReplacesBoth));
  RemoveReplacedArchives(install.path(), kMoonReplacesBoth);
  CHECK(std::filesystem::exists(install.path() / "data.grf"));
  CHECK(ReplacementsInForce(install.path()).empty());

  install.WriteFile("data.moon", SmallMoon("là"));
  CHECK(ReplacementsInForce(install.path()) == kMoonReplacesBoth);
}

// ─── moonclient.yml suit les archives montées ──────────────────────────────

namespace {

// Une configuration livrée : la liste `archives:` entre deux sections, une
// section `patcher:` qui a aussi une clé `archives`, et des commentaires.
constexpr const char* kShippedConfig =
    "# La configuration du client.\n"
    "servers:\n"
    "  - name: Moonlight\n"
    "    address: example.org\n"
    "archives:\n"
    "  - moonlight.grf\n"
    "  - data-2025-07-16.grf   # la plus récente\n"
    "  # une note au milieu de la liste\n"
    "  - data.grf\n"
    "patcher:\n"
    "  archives: https://example.org/data/\n";

constexpr const char* kMigratedConfig =
    "# La configuration du client.\n"
    "servers:\n"
    "  - name: Moonlight\n"
    "    address: example.org\n"
    "archives:\n"
    "  - moonlight.grf\n"
    "  - data.moon   # la plus récente\n"
    "  # une note au milieu de la liste\n"
    "patcher:\n"
    "  archives: https://example.org/data/\n";

constexpr const char* kByteOrderMark = "\xEF\xBB\xBF";

}  // namespace

TEST_CASE(
    "Configuration : l'archive nouvelle prend la ligne de la première remplacée, et le reste "
    "du fichier ne bouge pas",
    "[app][patcher][background]") {
  const auto rewritten = ConfigWithArchivesReplaced(kShippedConfig, kMoonReplacesBoth);
  REQUIRE(rewritten.has_value());
  CHECK(*rewritten == kMigratedConfig);
  // Déjà corrigée, elle ne change plus.
  CHECK_FALSE(ConfigWithArchivesReplaced(*rewritten, kMoonReplacesBoth).has_value());
}

TEST_CASE("Configuration : une liste qui nomme déjà l'archive nouvelle perd les remplacées",
          "[app][patcher][background]") {
  const std::string crlf =
      "archives:\r\n  - moonlight.grf\r\n  - data.moon\r\n  - data.grf\r\n"
      "  - data-2025-07-16.grf\r\nweb: example.org:8888\r\n";
  const auto rewritten = ConfigWithArchivesReplaced(crlf, kMoonReplacesBoth);
  REQUIRE(rewritten.has_value());
  CHECK(*rewritten ==
        "archives:\r\n  - moonlight.grf\r\n  - data.moon\r\nweb: example.org:8888\r\n");
}

TEST_CASE("Configuration : guillemets, tiret sans retrait et marque d'ordre des octets se gardent",
          "[app][patcher][background]") {
  const std::string bom = kByteOrderMark;
  const auto rewritten = ConfigWithArchivesReplaced(
      bom + "archives:\n- moonlight.grf\n- \"data-2025-07-16.grf\"\n- 'data.grf'\n",
      kMoonReplacesBoth);
  REQUIRE(rewritten.has_value());
  CHECK(*rewritten == bom + "archives:\n- moonlight.grf\n- \"data.moon\"\n");
}

TEST_CASE("Configuration : ce qui ne se relit pas, ou ne change pas, ne se réécrit pas",
          "[app][patcher][background]") {
  // Aucune archive remplacée dans la liste.
  CHECK_FALSE(
      ConfigWithArchivesReplaced("archives:\n  - moonlight.grf\n  - data.moon\n", kMoonReplacesBoth)
          .has_value());
  // Une liste en ligne.
  CHECK_FALSE(ConfigWithArchivesReplaced("archives: [moonlight.grf, data.grf]\n", kMoonReplacesBoth)
                  .has_value());
  // Une entrée qui n'est pas un nom d'archive.
  CHECK_FALSE(
      ConfigWithArchivesReplaced("archives:\n  - data.grf\n  - name: autre\n", kMoonReplacesBoth)
          .has_value());
  // Pas de liste du tout : la clé indentée est celle du patcher.
  CHECK_FALSE(
      ConfigWithArchivesReplaced("patcher:\n  archives: https://example.org/\n", kMoonReplacesBoth)
          .has_value());
}

TEST_CASE("Configuration : le fichier du disque est corrigé une fois, puis laissé tel quel",
          "[app][patcher][background]") {
  TempDirectory install;
  install.WriteText("moonclient.yml", kShippedConfig);
  const std::filesystem::path config = install.path() / "moonclient.yml";

  auto first = RewriteConfiguredArchives(config, kMoonReplacesBoth);
  REQUIRE(first.has_value());
  CHECK(*first);
  CHECK(ReadFile(config) == kMigratedConfig);

  auto second = RewriteConfiguredArchives(config, kMoonReplacesBoth);
  REQUIRE(second.has_value());
  CHECK_FALSE(*second);
  CHECK(ReadFile(config) == kMigratedConfig);

  // Sans fichier, l'échec se rend : l'appelant le journalise.
  CHECK_FALSE(
      RewriteConfiguredArchives(install.path() / "absent.yml", kMoonReplacesBoth).has_value());
}
