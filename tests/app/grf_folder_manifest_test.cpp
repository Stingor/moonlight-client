// Le manifeste du dossier GRF : ce qu'il range dans la GRF, ce qu'il en
// retire, et tout ce qu'il refuse.

#include "patcher/grf_folder_manifest.h"

#include <string>

#include <catch2/catch_test_macros.hpp>

using moonclient::patcher::GrfFolderFileUrl;
using moonclient::patcher::GrfFolderManifestUrl;
using moonclient::patcher::ParseGrfFolderManifest;

namespace {

const std::string kSha(64, 'a');
// « 인간족 », le dossier des sprites de personnage, en UTF-8 puis en CP949.
constexpr const char* kKoreanUtf8 = "\xEC\x9D\xB8\xEA\xB0\x84\xEC\xA1\xB1";
constexpr const char* kKoreanCp949 = "\xC0\xCE\xB0\xA3\xC1\xB7";

[[nodiscard]] std::string Manifest(const std::string& body) { return "moonclient-grf 1\n" + body; }

}  // namespace

TEST_CASE("Dossier GRF : un fichier et un retrait se lisent, en chemin de table CP949",
          "[app][patcher][grf_folder]") {
  const std::string korean_path = std::string("data/sprite/") + kKoreanUtf8 + "/body.spr";
  const auto entries = ParseGrfFolderManifest(
      Manifest(kSha + " 12 " + korean_path + "\r\n\n- data/texture/vieux fichier.bmp\n"));
  REQUIRE(entries.has_value());
  REQUIRE(entries->size() == 2);
  CHECK((*entries)[0].relative_path == korean_path);
  CHECK((*entries)[0].grf_path == std::string("data\\sprite\\") + kKoreanCp949 + "\\body.spr");
  CHECK((*entries)[0].size_bytes == 12);
  CHECK((*entries)[0].sha256_hex == kSha);
  CHECK_FALSE((*entries)[0].is_removed);
  CHECK((*entries)[1].is_removed);
  CHECK((*entries)[1].grf_path == "data\\texture\\vieux fichier.bmp");
}

TEST_CASE("Dossier GRF : un manifeste sans fichier est valable", "[app][patcher][grf_folder]") {
  const auto entries = ParseGrfFolderManifest("moonclient-grf 1\n");
  REQUIRE(entries.has_value());
  CHECK(entries->empty());
}

TEST_CASE("Dossier GRF : tout chemin douteux refuse le manifeste entier",
          "[app][patcher][grf_folder]") {
  const char* const refused[] = {
      "sprite/x.spr",                 // hors de data/
      "data/../x.spr",                // remonte
      "data//x.spr",                  // segment vide
      "data/./x.spr",                 // segment point
      "data\\x.spr",                  // antislash
      "data",                         // le dossier seul
      "data/d\xC3\xA9j\xC3\xA0.txt",  // « déjà » : le CP949 n'a pas ces lettres
  };
  for (const char* path : refused) {
    CAPTURE(path);
    CHECK_FALSE(ParseGrfFolderManifest(Manifest(kSha + " 1 " + path + "\n")).has_value());
    CHECK_FALSE(ParseGrfFolderManifest(Manifest(std::string("- ") + path + "\n")).has_value());
  }
}

TEST_CASE("Dossier GRF : la casse de data/ n'importe pas", "[app][patcher][grf_folder]") {
  const auto entries = ParseGrfFolderManifest(Manifest(kSha + " 1 DATA/x.spr\n"));
  REQUIRE(entries.has_value());
  CHECK((*entries)[0].grf_path == "DATA\\x.spr");
}

TEST_CASE("Dossier GRF : un chemin répété, même rangé puis retiré, est refusé",
          "[app][patcher][grf_folder]") {
  CHECK_FALSE(ParseGrfFolderManifest(Manifest(kSha + " 1 data/a.spr\n" + kSha + " 1 data/A.SPR\n"))
                  .has_value());
  CHECK_FALSE(ParseGrfFolderManifest(Manifest(kSha + " 1 data/a.spr\n- data/a.spr\n")).has_value());
}

TEST_CASE("Dossier GRF : en-tête, empreinte ou taille fausses sont refusées",
          "[app][patcher][grf_folder]") {
  CHECK_FALSE(ParseGrfFolderManifest("moonclient-mirror 1\n").has_value());
  CHECK_FALSE(ParseGrfFolderManifest("").has_value());
  CHECK_FALSE(
      ParseGrfFolderManifest(Manifest(std::string(64, 'A') + " 1 data/a.spr\n")).has_value());
  CHECK_FALSE(ParseGrfFolderManifest(Manifest(kSha + " x data/a.spr\n")).has_value());
  CHECK_FALSE(ParseGrfFolderManifest(Manifest(kSha + " 1\n")).has_value());
  CHECK_FALSE(ParseGrfFolderManifest(Manifest("-data/a.spr\n")).has_value());
}

TEST_CASE("Dossier GRF : les adresses du manifeste et des fichiers", "[app][patcher][grf_folder]") {
  CHECK(GrfFolderManifestUrl("https://h/moonpatcher/manifest.php") ==
        "https://h/moonpatcher/manifest.php?grf=1");
  CHECK(GrfFolderManifestUrl("https://h/manifest.php?cle=1") ==
        "https://h/manifest.php?cle=1&grf=1");
  CHECK(GrfFolderFileUrl("https://h/moonpatcher/manifest.php?cle=1", "data/a b.spr") ==
        "https://h/moonpatcher/grf/data/a%20b.spr");
}
