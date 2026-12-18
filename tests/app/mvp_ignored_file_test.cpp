// LES MVP IGNORÉS DU CARNET DE CHASSE, sur le disque.

#include "mvp/mvp_ignored_file.h"

#include <filesystem>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "support/temp_directory.h"

using moonclient::kMvpIgnoredFileName;
using moonclient::LoadMvpIgnored;
using moonclient::MvpIgnoredMvp;
using moonclient::ReadMvpIgnored;
using moonclient::SaveMvpIgnored;
using moonclient::WriteMvpIgnored;
using ro::test_support::TempDirectory;

namespace {

const std::vector<MvpIgnoredMvp> kTwoIgnored = {
    {.mob_id = 1039, .map = "gef_dun03"},
    {.mob_id = 0, .map = "lhz_dun03"},
};

}  // namespace

TEST_CASE("MVP ignorés : le texte s'écrit et se relit à l'identique", "[app][mvp]") {
  const std::string text = WriteMvpIgnored(kTwoIgnored);
  // Les clés sont anglaises, l'en-tête dit le format.
  CHECK(text.starts_with("# Les MVP ignorés du carnet de chasse"));
  CHECK(text.find("ignored:") != std::string::npos);
  CHECK(text.find("mob: 1039") != std::string::npos);
  std::vector<MvpIgnoredMvp> read;
  REQUIRE(ReadMvpIgnored(text, read));
  CHECK(read == kTwoIgnored);
}

TEST_CASE("MVP ignorés : une entrée sans carte, hors du fil ou en double est sautée",
          "[app][mvp]") {
  std::vector<MvpIgnoredMvp> read;
  REQUIRE(
      ReadMvpIgnored("ignored:\n"
                     "  - {mob: 1039, map: gef_dun03}\n"
                     "  - {mob: 1040}\n"
                     "  - {mob: 70000, map: prt_maze03}\n"
                     "  - {mob: -1, map: prt_maze03}\n"
                     "  - {mob: 1039, map: gef_dun03}\n"
                     "  - {mob: 1038, map: \"\"}\n",
                     read));
  REQUIRE(read.size() == 1);
  CHECK(read[0] == MvpIgnoredMvp{.mob_id = 1039, .map = "gef_dun03"});
}

TEST_CASE("MVP ignorés : un texte vide est une liste vide, un texte faux est refusé",
          "[app][mvp]") {
  std::vector<MvpIgnoredMvp> read = kTwoIgnored;
  REQUIRE(ReadMvpIgnored("", read));
  CHECK(read.empty());

  // ILLISIBLE : la liste reçue reste intacte.
  read = kTwoIgnored;
  CHECK_FALSE(ReadMvpIgnored("ignored: [", read));
  CHECK_FALSE(ReadMvpIgnored("- une liste", read));
  CHECK_FALSE(ReadMvpIgnored("ignored: 3", read));
  CHECK(read == kTwoIgnored);
}

TEST_CASE("MVP ignorés : le fichier absent est une liste vide, et s'écrit sous savedata",
          "[app][mvp]") {
  const TempDirectory client;
  std::vector<MvpIgnoredMvp> read = kTwoIgnored;
  REQUIRE(LoadMvpIgnored(client.path(), read));
  CHECK(read.empty());

  REQUIRE(SaveMvpIgnored(client.path(), kTwoIgnored));
  CHECK(std::filesystem::exists(client.path() / "savedata" / kMvpIgnoredFileName));
  REQUIRE(LoadMvpIgnored(client.path(), read));
  CHECK(read == kTwoIgnored);

  // ILLISIBLE SUR LE DISQUE : refusé, pour que l'étage ne le réécrive pas.
  client.WriteText(std::filesystem::path("savedata") / kMvpIgnoredFileName, "ignored: [");
  CHECK_FALSE(LoadMvpIgnored(client.path(), read));
}
