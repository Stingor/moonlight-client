// Un VFS qui monte ensemble des GRF et des `.moon` (ADR 0164).

#include "ro/vfs/mounted_archive.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/error.h"
#include "ro/core/file_stamp.h"
#include "ro/vfs/vfs.h"

#include "support/grf_builder.h"
#include "support/moon_builder.h"
#include "support/temp_directory.h"

using ro::core::FileStamp;
using ro::test_support::BuildGrf;
using ro::test_support::Bytes;
using ro::test_support::PackMoonFiles;
using ro::test_support::TempDirectory;
using ro::vfs::MountedArchive;
using ro::vfs::Vfs;

namespace {

std::string TextOf(const std::vector<std::uint8_t>& bytes) { return {bytes.begin(), bytes.end()}; }

// Un `.moon` et un GRF qui portent tous deux « data\partage.txt ».
void MakeMixedClient(const TempDirectory& client) {
  client.WriteFile("base.moon",
                   PackMoonFiles({{"data\\partage.txt", Bytes("dans le moon")},
                                  {"data\\seul_moon.txt", Bytes("seul dans le moon")}}));
  client.WriteFile("patch.grf", BuildGrf({{"data\\partage.txt", Bytes("dans le grf")},
                                          {"data\\seul_grf.txt", Bytes("seul dans le grf")}}));
}

std::string ReadText(Vfs& vfs, std::string_view path) {
  auto bytes = vfs.Read(path);
  REQUIRE(bytes.has_value());
  return TextOf(*bytes);
}

}  // namespace

TEST_CASE("VFS mixte : un GRF et un .moon se montent ensemble, l'ordre de la liste décide",
          "[vfs][moon]") {
  TempDirectory client;
  MakeMixedClient(client);

  auto moon_first = Vfs::Mount({.root = client.path(), .archives = {"base.moon", "patch.grf"}});
  REQUIRE(moon_first.has_value());
  REQUIRE(moon_first->archives().size() == 2);
  CHECK(moon_first->archives()[0].kind() == MountedArchive::Kind::kMoon);
  CHECK(moon_first->archives()[1].kind() == MountedArchive::Kind::kGrf);
  CHECK(ReadText(*moon_first, "data\\partage.txt") == "dans le moon");
  CHECK(ReadText(*moon_first, "DATA/seul_grf.txt") == "seul dans le grf");
  CHECK(ReadText(*moon_first, "data/Seul_Moon.txt") == "seul dans le moon");
  CHECK(moon_first->Contains("data\\seul_moon.txt"));
  CHECK_FALSE(moon_first->Contains("data\\absent.txt"));
  CHECK(moon_first->List("data\\", ".txt") ==
        std::vector<std::string>{"data\\partage.txt", "data\\seul_grf.txt", "data\\seul_moon.txt"});

  auto grf_first = Vfs::Mount({.root = client.path(), .archives = {"patch.grf", "base.moon"}});
  REQUIRE(grf_first.has_value());
  CHECK(ReadText(*grf_first, "data\\partage.txt") == "dans le grf");
  CHECK(ReadText(*grf_first, "data\\seul_moon.txt") == "seul dans le moon");
}

TEST_CASE("VFS mixte : le dossier data\\ passe aussi devant un .moon", "[vfs][moon]") {
  TempDirectory client;
  MakeMixedClient(client);
  client.WriteText("data/partage.txt", "sur le disque");

  auto vfs = Vfs::Mount({.root = client.path(), .archives = {"base.moon"}});
  REQUIRE(vfs.has_value());
  CHECK(ReadText(*vfs, "data\\partage.txt") == "sur le disque");
  CHECK(ReadText(*vfs, "data\\seul_moon.txt") == "seul dans le moon");
}

TEST_CASE("VFS mixte : le format se reconnaît à sa signature, pas à son extension", "[vfs][moon]") {
  TempDirectory client;
  client.WriteFile("deguise.grf", PackMoonFiles({{"data\\a.txt", Bytes("moon")}}));
  client.WriteFile("deguise.moon", BuildGrf({{"data\\b.txt", Bytes("grf")}}));

  auto vfs = Vfs::Mount({.root = client.path(),
                         .archives = {"deguise.grf", "deguise.moon"},
                         .skip_unreadable_archives = false});
  REQUIRE(vfs.has_value());
  REQUIRE(vfs->archives().size() == 2);
  CHECK(vfs->archives()[0].kind() == MountedArchive::Kind::kMoon);
  CHECK(vfs->archives()[0].version() == ro::formats::kMoonVersion);
  CHECK(vfs->archives()[1].kind() == MountedArchive::Kind::kGrf);
  CHECK(ReadText(*vfs, "data\\a.txt") == "moon");
  CHECK(ReadText(*vfs, "data\\b.txt") == "grf");
}

TEST_CASE("VFS mixte : un .moon abîmé est ignoré comme un GRF illisible, ou arrête le montage",
          "[vfs][moon]") {
  TempDirectory client;
  MakeMixedClient(client);
  std::vector<std::uint8_t> broken = PackMoonFiles({{"data\\a.txt", Bytes("a")}});
  broken.resize(broken.size() / 2);
  client.WriteFile("abime.moon", broken);

  auto skipping = Vfs::Mount({.root = client.path(), .archives = {"abime.moon", "patch.grf"}});
  REQUIRE(skipping.has_value());
  REQUIRE(skipping->archives().size() == 1);
  CHECK(skipping->archives()[0].kind() == MountedArchive::Kind::kGrf);

  auto strict = Vfs::Mount({.root = client.path(),
                            .archives = {"abime.moon", "patch.grf"},
                            .skip_unreadable_archives = false});
  CHECK_FALSE(strict.has_value());
}

TEST_CASE("VFS mixte : l'état d'un fichier d'un .moon nomme son bloc et sa place", "[vfs][moon]") {
  TempDirectory client;
  // Un bloc par fichier : « a.txt » prend le bloc 0, « b.txt » le bloc 1.
  constexpr std::uint32_t kOneFilePerBlock = 1;
  constexpr std::string_view kFirst = "premier";
  constexpr std::string_view kSecond = "le second";
  client.WriteFile("blocs.moon",
                   PackMoonFiles({{"data\\a.txt", Bytes(kFirst)}, {"data\\b.txt", Bytes(kSecond)}},
                                 kOneFilePerBlock));
  auto vfs = Vfs::Mount({.root = client.path(), .archives = {"blocs.moon"}});
  REQUIRE(vfs.has_value());

  const auto first = vfs->Stamp("data\\a.txt");
  const auto second = vfs->Stamp("data\\b.txt");
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  CHECK(first->origin == FileStamp::Origin::kArchive);
  CHECK(first->container == "blocs.moon");
  CHECK(first->offset == 0);
  CHECK(first->size == kFirst.size());
  CHECK(second->offset == std::uint64_t{1} << 32);
  CHECK(second->size == kSecond.size());
  CHECK(second->stored_size > 0);
  CHECK(second->written_ticks == 0);
  CHECK_FALSE(vfs->Stamp("data\\c.txt").has_value());
}
