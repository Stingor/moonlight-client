#include "ro/formats/moon_archive.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/byte_source.h"
#include "ro/core/error.h"

#include "support/grf_builder.h"
#include "support/moon_builder.h"

using ro::core::ErrorCode;
using ro::core::MemoryByteSource;
using ro::formats::HasMoonSignature;
using ro::formats::kMoonCachedBlocks;
using ro::formats::kMoonLargestBlockBytes;
using ro::formats::MoonArchive;
using ro::formats::MoonBlockCodec;
using ro::test_support::BuildGrf;
using ro::test_support::BuildMoon;
using ro::test_support::Bytes;
using ro::test_support::MakeMoonLayout;
using ro::test_support::MoonLayout;

namespace {

ro::core::Result<MoonArchive> OpenBytes(std::vector<std::uint8_t> archive) {
  return MoonArchive::Open(std::make_unique<MemoryByteSource>(std::move(archive)));
}

std::vector<std::uint8_t> Join(std::string_view first, std::string_view second) {
  std::vector<std::uint8_t> joined = Bytes(first);
  const std::vector<std::uint8_t> tail = Bytes(second);
  joined.insert(joined.end(), tail.begin(), tail.end());
  return joined;
}

constexpr std::string_view kReadme = "bonjour le monde";
constexpr std::string_view kSprite = "octets de sprite";
constexpr std::string_view kTexture = "une texture";

// Deux blocs : le premier porte deux fichiers, le second un ; la dernière
// entrée recopie la première.
MoonLayout SampleLayout(bool stored = false) {
  MoonLayout layout = MakeMoonLayout({Join(kReadme, kSprite), Bytes(kTexture)}, stored);
  const auto readme_size = static_cast<std::uint32_t>(kReadme.size());
  const auto sprite_size = static_cast<std::uint32_t>(kSprite.size());
  layout.entries = {
      {"data\\readme.txt", 0, 0, readme_size},
      {"data\\sprite\\poring.spr", 0, readme_size, sprite_size},
      {"data\\texture\\a.bmp", 1, 0, static_cast<std::uint32_t>(kTexture.size())},
      {"data\\zz.txt", 0, 0, readme_size},
  };
  return layout;
}

std::string Text(const std::vector<std::uint8_t>& bytes) { return {bytes.begin(), bytes.end()}; }

ErrorCode RefusalOf(const MoonLayout& layout) {
  auto archive = OpenBytes(BuildMoon(layout));
  REQUIRE_FALSE(archive.has_value());
  return archive.error().code;
}

}  // namespace

TEST_CASE("Archive .moon : chaque fichier se lit sous la clé du client", "[formats][moon]") {
  auto archive = OpenBytes(BuildMoon(SampleLayout()));
  REQUIRE(archive.has_value());
  CHECK(archive->entry_count() == 4);

  auto readme = archive->Read("DATA/Readme.TXT");
  REQUIRE(readme.has_value());
  CHECK(Text(*readme) == kReadme);
  auto sprite = archive->Read("data\\sprite\\poring.spr");
  REQUIRE(sprite.has_value());
  CHECK(Text(*sprite) == kSprite);
  auto texture = archive->Read("data/texture/A.bmp");
  REQUIRE(texture.has_value());
  CHECK(Text(*texture) == kTexture);

  // Le doublon désigne les octets de l'autre.
  const auto* original = archive->Find("data\\readme.txt");
  const auto* twin = archive->Find("data\\zz.txt");
  REQUIRE(original != nullptr);
  REQUIRE(twin != nullptr);
  CHECK(twin->block == original->block);
  CHECK(twin->offset == original->offset);

  CHECK_FALSE(archive->Contains("data\\absent.txt"));
  auto absent = archive->Read("data\\absent.txt");
  REQUIRE_FALSE(absent.has_value());
  CHECK(absent.error().code == ErrorCode::kNotFound);

  CHECK(archive->NamesStartingWith("Data/Sprite") ==
        std::vector<std::string_view>{"data\\sprite\\poring.spr"});
  CHECK(archive->names() == std::vector<std::string>{"data\\readme.txt", "data\\sprite\\poring.spr",
                                                     "data\\texture\\a.bmp", "data\\zz.txt"});
}

TEST_CASE("Archive .moon : un bloc brut se lit en place", "[formats][moon]") {
  auto archive = OpenBytes(BuildMoon(SampleLayout(/*stored=*/true)));
  REQUIRE(archive.has_value());
  CHECK(archive->blocks()[0].codec == MoonBlockCodec::kStored);
  auto sprite = archive->Read("data\\sprite\\poring.spr");
  REQUIRE(sprite.has_value());
  CHECK(Text(*sprite) == kSprite);
}

TEST_CASE("Archive .moon : plus de blocs que le cache n'en garde se relisent juste",
          "[formats][moon]") {
  std::vector<std::vector<std::uint8_t>> contents;
  for (std::size_t at = 0; at < kMoonCachedBlocks + 3; ++at) {
    contents.push_back(Bytes("contenu du bloc " + std::to_string(at)));
  }
  MoonLayout layout = MakeMoonLayout(contents);
  for (std::uint32_t at = 0; at < contents.size(); ++at) {
    layout.entries.push_back(
        {"f" + std::to_string(10 + at), at, 0, static_cast<std::uint32_t>(contents[at].size())});
  }
  auto archive = OpenBytes(BuildMoon(layout));
  REQUIRE(archive.has_value());
  const auto check = [&](std::uint32_t at) {
    auto read = archive->Read("f" + std::to_string(10 + at));
    REQUIRE(read.has_value());
    CHECK(*read == contents[at]);
  };
  for (std::uint32_t at = 0; at < contents.size(); ++at) {
    check(at);
  }
  // À rebours : les derniers blocs sont encore dans le cache, pas les premiers,
  // que le premier tour en a fait sortir.
  for (std::uint32_t at = static_cast<std::uint32_t>(contents.size()); at-- > 0;) {
    check(at);
  }
}

TEST_CASE("Archive .moon : la signature se reconnaît sans ouvrir l'archive", "[formats][moon]") {
  MemoryByteSource moon(BuildMoon(SampleLayout()));
  CHECK(HasMoonSignature(moon));
  MemoryByteSource grf(BuildGrf({{"data\\a.txt", Bytes("a")}}));
  CHECK_FALSE(HasMoonSignature(grf));
  MemoryByteSource tiny(Bytes("MOON"));
  CHECK_FALSE(HasMoonSignature(tiny));
}

TEST_CASE("Archive .moon : un en-tête faux est refusé", "[formats][moon]") {
  MoonLayout layout = SampleLayout();
  layout.signature = std::string("MOONARX\0", 8);
  CHECK(RefusalOf(layout) == ErrorCode::kBadSignature);

  layout = SampleLayout();
  layout.version = 2;
  CHECK(RefusalOf(layout) == ErrorCode::kUnsupportedVersion);

  layout = SampleLayout();
  layout.reserved = 1;
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);

  // L'index ne rend pas la taille annoncée.
  layout = SampleLayout();
  layout.index_size_error = 1;
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);

  // Un fichier coupé : l'index sort du fichier.
  std::vector<std::uint8_t> cut = BuildMoon(SampleLayout());
  cut.pop_back();
  auto truncated = OpenBytes(std::move(cut));
  REQUIRE_FALSE(truncated.has_value());
  CHECK(truncated.error().code == ErrorCode::kCorruptData);
}

TEST_CASE("Archive .moon : un bloc mal placé ou démesuré est refusé", "[formats][moon]") {
  MoonLayout layout = SampleLayout();
  layout.blocks[0].offset = 0;  // sur l'en-tête
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);

  layout = SampleLayout();
  layout.blocks[1].stored_size += 1;  // mord sur l'index
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);

  layout = SampleLayout();
  layout.blocks[0].size = kMoonLargestBlockBytes + 1;
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);

  layout = SampleLayout();
  layout.blocks[0].codec = static_cast<MoonBlockCodec>(7);
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);

  layout = SampleLayout(/*stored=*/true);
  layout.blocks[0].size += 1;  // un bloc brut a deux tailles égales
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);
}

TEST_CASE("Archive .moon : une entrée fausse est refusée", "[formats][moon]") {
  MoonLayout layout = SampleLayout();
  layout.entries[0].size = 1'000;  // déborde de son bloc
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);

  layout = SampleLayout();
  layout.entries[0].block = 9;
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);

  // Un nom que le client ne chercherait jamais tel quel.
  layout = SampleLayout();
  layout.entries[0].name = "Data\\readme.txt";
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);
  layout = SampleLayout();
  layout.entries[0].name = "data/readme.txt";
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);
  layout = SampleLayout();
  layout.entries[0].name.clear();
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);

  layout = SampleLayout();
  std::swap(layout.entries[0], layout.entries[1]);
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);

  layout = SampleLayout();
  layout.entries[1].name = layout.entries[0].name;
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);

  layout = SampleLayout();
  layout.index_tail = {0};
  CHECK(RefusalOf(layout) == ErrorCode::kCorruptData);
}

TEST_CASE("Archive .moon : un bloc illisible se dit à la lecture du fichier", "[formats][moon]") {
  MoonLayout layout = SampleLayout();
  for (std::uint8_t& byte : layout.payloads[1]) {
    byte = static_cast<std::uint8_t>(~byte);
  }
  // Les blocs ne se lisent pas à l'ouverture.
  auto archive = OpenBytes(BuildMoon(layout));
  REQUIRE(archive.has_value());
  auto texture = archive->Read("data\\texture\\a.bmp");
  REQUIRE_FALSE(texture.has_value());
  CHECK(texture.error().code == ErrorCode::kCorruptData);
  // L'autre bloc reste lisible.
  auto readme = archive->Read("data\\readme.txt");
  REQUIRE(readme.has_value());
  CHECK(Text(*readme) == kReadme);

  // Un flux zstd plus court que la taille que son bloc annonce.
  layout = SampleLayout();
  layout.blocks[0].size += 1;
  archive = OpenBytes(BuildMoon(layout));
  REQUIRE(archive.has_value());
  auto short_block = archive->Read("data\\readme.txt");
  REQUIRE_FALSE(short_block.has_value());
  CHECK(short_block.error().code == ErrorCode::kCorruptData);
}
