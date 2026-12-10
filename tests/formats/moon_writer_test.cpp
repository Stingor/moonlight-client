#include "ro/formats/moon_writer.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/byte_sink.h"
#include "ro/core/byte_source.h"
#include "ro/core/error.h"
#include "ro/formats/moon_archive.h"

#include "support/grf_builder.h"

using ro::core::ErrorCode;
using ro::core::MemoryByteSink;
using ro::core::MemoryByteSource;
using ro::formats::MoonArchive;
using ro::formats::MoonBlockCodec;
using ro::formats::MoonFileReader;
using ro::formats::MoonWriteOptions;
using ro::formats::MoonWriteReport;
using ro::formats::WriteMoonArchive;
using ro::test_support::Bytes;

namespace {

struct SourceFile {
  std::string name;
  std::vector<std::uint8_t> content;
};

// Les fichiers d'une écriture, et combien de fois chacun a été lu.
struct Sources {
  std::vector<std::string> names;
  std::vector<std::vector<std::uint8_t>> contents;
  std::vector<int> reads;

  explicit Sources(std::vector<SourceFile> files) {
    for (SourceFile& file : files) {
      names.push_back(std::move(file.name));
      contents.push_back(std::move(file.content));
    }
    reads.assign(names.size(), 0);
  }

  [[nodiscard]] MoonFileReader Reader() {
    return [this](std::size_t at) -> ro::core::Result<std::vector<std::uint8_t>> {
      ++reads[at];
      return contents[at];
    };
  }
};

struct Written {
  ro::core::Result<MoonWriteReport> report;
  std::vector<std::uint8_t> bytes;
};

Written Write(Sources& sources, const MoonWriteOptions& options = {}) {
  MemoryByteSink sink;
  auto report = WriteMoonArchive(sources.names, sources.Reader(), options, sink);
  return {std::move(report), sink.bytes()};
}

MoonArchive Open(std::vector<std::uint8_t> bytes) {
  auto archive = MoonArchive::Open(std::make_unique<MemoryByteSource>(std::move(bytes)));
  REQUIRE(archive.has_value());
  return std::move(*archive);
}

// Des octets qui ne se compressent pas : un générateur congruentiel, dont on
// ne garde que l'octet de poids fort.
std::vector<std::uint8_t> Noise(std::size_t count) {
  constexpr std::uint32_t kMultiplier = 1'664'525;
  constexpr std::uint32_t kIncrement = 1'013'904'223;
  constexpr int kHighByteShift = 24;
  std::vector<std::uint8_t> bytes(count);
  std::uint32_t state = 1;
  for (std::uint8_t& byte : bytes) {
    state = state * kMultiplier + kIncrement;
    byte = static_cast<std::uint8_t>(state >> kHighByteShift);
  }
  return bytes;
}

}  // namespace

TEST_CASE("Écrivain .moon : chaque fichier revient octet pour octet", "[formats][moon]") {
  // « 몬스터 » en CP949 : un nom coréen, que la normalisation ne touche pas.
  const std::string korean = "data\\sprite\\\xB8\xF3\xBD\xBA\xC5\xCD\\Poring.SPR";
  Sources sources({
      {"Data/Readme.TXT", Bytes("bonjour")},
      {korean, Bytes("un sprite coréen")},
      {"data\\vide.txt", {}},
      {"data\\copie.txt", Bytes("bonjour")},
      {"data\\texture\\a.bmp", Bytes("une texture")},
  });
  Written written = Write(sources);
  REQUIRE(written.report.has_value());
  CHECK(written.report->files == 5);
  CHECK(written.report->distinct_files == 4);

  MoonArchive archive = Open(std::move(written.bytes));
  CHECK(archive.entry_count() == 5);
  for (std::size_t at = 0; at < sources.names.size(); ++at) {
    auto read = archive.Read(sources.names[at]);
    REQUIRE(read.has_value());
    CHECK(*read == sources.contents[at]);
  }
  CHECK(archive.Contains("data\\sprite\\\xB8\xF3\xBD\xBA\xC5\xCD\\poring.spr"));

  const auto* original = archive.Find("data\\readme.txt");
  const auto* twin = archive.Find("data\\copie.txt");
  REQUIRE(original != nullptr);
  REQUIRE(twin != nullptr);
  CHECK(twin->block == original->block);
  CHECK(twin->offset == original->offset);
}

TEST_CASE("Écrivain .moon : les fichiers se rangent par extension, puis par nom",
          "[formats][moon]") {
  // Deux fichiers de dix octets par bloc de vingt : un bloc par extension.
  Sources sources({
      {"a.txt", Bytes("aaaaaaaaaa")},
      {"b.spr", Bytes("bbbbbbbbbb")},
      {"c.txt", Bytes("cccccccccc")},
      {"d.spr", Bytes("dddddddddd")},
  });
  constexpr std::uint32_t kTwoFilesBlock = 20;
  Written written = Write(
      sources, {.block_bytes = kTwoFilesBlock, .order = ro::formats::MoonFileOrder::kByExtension});
  REQUIRE(written.report.has_value());
  CHECK(written.report->blocks == 2);
  MoonArchive archive = Open(std::move(written.bytes));
  CHECK(archive.Find("a.txt")->block == archive.Find("c.txt")->block);
  CHECK(archive.Find("b.spr")->block == archive.Find("d.spr")->block);
  CHECK(archive.Find("a.txt")->block != archive.Find("b.spr")->block);
}

TEST_CASE("Écrivain .moon : par défaut rangé par nom, un .spr partage le bloc de son .act",
          "[formats][moon]") {
  Sources sources({
      {"poring.spr", Bytes("pppppppppp")},
      {"zombie.act", Bytes("zzzzzzzzzz")},
      {"poring.act", Bytes("qqqqqqqqqq")},
      {"zombie.spr", Bytes("yyyyyyyyyy")},
  });
  constexpr std::uint32_t kTwoFilesBlock = 20;
  // L'ordre n'est pas donné : c'est le défaut qui s'éprouve.
  Written written = Write(sources, {.block_bytes = kTwoFilesBlock});
  REQUIRE(written.report.has_value());
  CHECK(written.report->blocks == 2);
  MoonArchive archive = Open(std::move(written.bytes));
  CHECK(archive.Find("poring.spr")->block == archive.Find("poring.act")->block);
  CHECK(archive.Find("zombie.spr")->block == archive.Find("zombie.act")->block);
  CHECK(archive.Find("poring.spr")->block != archive.Find("zombie.spr")->block);
}

TEST_CASE("Écrivain .moon : un gros fichier a son bloc, et ce qui ne rétrécit pas reste brut",
          "[formats][moon]") {
  constexpr std::uint32_t kSmallBlock = 1'024;
  constexpr std::size_t kLargerThanBlock = 4'096;
  Sources sources({
      {"bruit.bin", Noise(kLargerThanBlock)},
      {"texte.txt", Bytes(std::string(kSmallBlock / 2, 'x'))},
  });
  Written written = Write(sources, {.block_bytes = kSmallBlock});
  REQUIRE(written.report.has_value());
  CHECK(written.report->blocks == 2);
  CHECK(written.report->stored_blocks == 1);
  MoonArchive archive = Open(std::move(written.bytes));
  const auto* noise = archive.Find("bruit.bin");
  const auto* text = archive.Find("texte.txt");
  REQUIRE(noise != nullptr);
  REQUIRE(text != nullptr);
  CHECK(archive.blocks()[noise->block].codec == MoonBlockCodec::kStored);
  CHECK(archive.blocks()[noise->block].size == kLargerThanBlock);
  CHECK(archive.blocks()[text->block].codec == MoonBlockCodec::kZstd);
  auto read = archive.Read("bruit.bin");
  REQUIRE(read.has_value());
  CHECK(*read == sources.contents[0]);
}

TEST_CASE("Écrivain .moon : un doublon se confirme sur ses octets", "[formats][moon]") {
  // Un bloc par fichier : le doublon de « a.txt » se trouve dans un bloc déjà
  // fermé, et se relit pour être comparé.
  constexpr std::uint32_t kOneFileBlock = 8;
  Sources sources({
      {"a.txt", Bytes("pareil!!")},
      {"b.txt", Bytes("autre!!!")},
      {"c.txt", Bytes("pareil!!")},
  });
  Written written = Write(sources, {.block_bytes = kOneFileBlock});
  REQUIRE(written.report.has_value());
  CHECK(written.report->distinct_files == 2);
  CHECK(sources.reads[0] == 2);
  // Même taille, autres octets : aucun partage.
  MoonArchive archive = Open(std::move(written.bytes));
  CHECK(archive.Find("b.txt")->block != archive.Find("a.txt")->block);
  CHECK(archive.Find("c.txt")->block == archive.Find("a.txt")->block);
}

TEST_CASE("Écrivain .moon : plusieurs fils écrivent la même archive qu'un seul",
          "[formats][moon]") {
  std::vector<SourceFile> files;
  for (int at = 0; at < 12; ++at) {
    files.push_back(
        {"f" + std::to_string(at) + ".txt", Bytes(std::string(40, static_cast<char>('a' + at)))});
  }
  constexpr std::uint32_t kTinyBlock = 64;
  Sources one(files);
  Sources several(files);
  Written alone = Write(one, {.block_bytes = kTinyBlock, .compression_threads = 1});
  Written together = Write(several, {.block_bytes = kTinyBlock, .compression_threads = 4});
  REQUIRE(alone.report.has_value());
  REQUIRE(together.report.has_value());
  CHECK(alone.bytes == together.bytes);
}

TEST_CASE("Écrivain .moon : ce qui ne s'écrit pas est refusé", "[formats][moon]") {
  Sources twins({{"a.txt", Bytes("1")}, {"A.TXT", Bytes("2")}});
  Written written = Write(twins);
  REQUIRE_FALSE(written.report.has_value());
  CHECK(written.report.error().code == ErrorCode::kInvalidArgument);

  Sources one({{"a.txt", Bytes("1")}});
  CHECK_FALSE(Write(one, {.block_bytes = 0}).report.has_value());
  CHECK_FALSE(Write(one, {.zstd_level = 0}).report.has_value());
  CHECK_FALSE(Write(one, {.zstd_level = 99}).report.has_value());
  CHECK_FALSE(Write(one, {.compression_threads = 0}).report.has_value());

  MemoryByteSink used;
  REQUIRE(used.Append(Bytes("déjà là")).has_value());
  CHECK_FALSE(WriteMoonArchive(one.names, one.Reader(), {}, used).has_value());

  // Une lecture qui échoue arrête l'écriture, et nomme le fichier.
  const MoonFileReader failing = [](std::size_t) -> ro::core::Result<std::vector<std::uint8_t>> {
    return ro::core::Fail(ErrorCode::kIoFailure, "disque débranché");
  };
  MemoryByteSink sink;
  auto failed = WriteMoonArchive(one.names, failing, {}, sink);
  REQUIRE_FALSE(failed.has_value());
  CHECK(failed.error().code == ErrorCode::kIoFailure);
  CHECK(failed.error().detail.find("a.txt") != std::string::npos);
}
