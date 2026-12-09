// LA GARDE-ROBE LIT LE .IMF DU CORPS : sur les images qu'il désigne, la tête
// se dessine avant le corps, donc derrière lui.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/formats/imf.h"
#include "ro/render/actor_layers.h"
#include "ro/render/actor_sprite.h"
#include "ro/render/actor_wardrobe.h"
#include "ro/render/sprite_catalog.h"
#include "ro/render/sprite_frame.h"
#include "ro/vfs/vfs.h"

#include "support/actor_client.h"
#include "support/grf_builder.h"
#include "support/imf_builder.h"
#include "support/temp_directory.h"

using ro::formats::ImfFrame;
using ro::render::ActorOutfit;
using ro::render::ActorPart;
using ro::render::ActorWardrobe;
using ro::render::ComposedActor;
using ro::render::kAnimationIdle;
using ro::render::LoadSpriteCatalog;
using ro::test_support::BuildGrf;
using ro::test_support::BuildImf;
using ro::test_support::Entry;
using ro::test_support::GrfFileSpec;
using ro::test_support::ImfSpec;
using ro::test_support::MakeClient;
using ro::test_support::Novice;
using ro::test_support::TempDirectory;
using ro::vfs::Vfs;

namespace {

constexpr std::string_view kNoviceImf = "data\\imf\\초보자_남.imf";
constexpr std::string_view kImfArchive = "imf.grf";
constexpr std::string_view kSpriteArchive = "sprites.grf";

// L'attente, de face (direction zéro) et de dos (direction trois).
constexpr std::size_t kFacing = 0;
constexpr std::size_t kBackTurned = 3;

// Le corps tiré d'abord, puis la tête tirée d'abord.
constexpr ImfFrame kBodyFirst{1, 0, 0};
constexpr ImfFrame kHeadFirst{0, 0, 0};
constexpr ImfFrame kHeadDrawnFirst{1, 0, 0};
constexpr ImfFrame kBodyAfter{0, 0, 0};

// Les quatre premières actions de l'attente, deux images chacune. De face, la
// tête passe derrière à la seconde image ; de dos, à la première.
ImfSpec IdleLayers() {
  ImfSpec layers(2);
  for (std::size_t action = 0; action <= kBackTurned; ++action) {
    layers[0].push_back({kBodyFirst, kBodyFirst});
    layers[1].push_back({kHeadFirst, kHeadFirst});
  }
  layers[0][kFacing][1] = kBodyAfter;
  layers[1][kFacing][1] = kHeadDrawnFirst;
  layers[0][kBackTurned][0] = kBodyAfter;
  layers[1][kBackTurned][0] = kHeadDrawnFirst;
  return layers;
}

// Le rang de dessin du premier calque de cette partie.
std::size_t FirstDrawOf(const ComposedActor& composed, ActorPart part) {
  for (std::size_t index = 0; index < composed.parts.size(); ++index) {
    if (composed.parts[index] == part) {
      return index;
    }
  }
  return composed.parts.size();
}

bool HeadBeforeBody(ActorOutfit& outfit, std::size_t direction, std::size_t frame) {
  const ComposedActor& composed = outfit.Composed(kAnimationIdle, direction, 0.0F, true, frame);
  const std::size_t head = FirstDrawOf(composed, ActorPart::kHead);
  const std::size_t body = FirstDrawOf(composed, ActorPart::kBody);
  REQUIRE(head < composed.parts.size());
  REQUIRE(body < composed.parts.size());
  return head < body;
}

void WriteImfArchive(const TempDirectory& client, std::vector<std::uint8_t> imf) {
  std::vector<GrfFileSpec> files;
  files.push_back(Entry(kNoviceImf, std::move(imf)));
  client.WriteFile(std::string(kImfArchive), BuildGrf(files));
}

}  // namespace

TEST_CASE("Garde-robe : la tête passe derrière le corps sur les images que le .imf désigne",
          "[render][wardrobe][imf]") {
  TempDirectory client;
  MakeClient(client);
  WriteImfArchive(client, BuildImf(IdleLayers()));
  auto vfs = Vfs::Mount(
      {.root = client.path(), .archives = {std::string(kImfArchive), std::string(kSpriteArchive)}});
  REQUIRE(vfs.has_value());
  auto catalog = LoadSpriteCatalog(*vfs);
  REQUIRE(catalog.has_value());
  ActorWardrobe wardrobe(*vfs, std::move(*catalog));

  ActorOutfit* outfit = wardrobe.OutfitFor(Novice());
  REQUIRE(outfit != nullptr);
  CHECK_FALSE(HeadBeforeBody(*outfit, kFacing, 0));
  CHECK(HeadBeforeBody(*outfit, kFacing, 1));
  CHECK(HeadBeforeBody(*outfit, kBackTurned, 0));
  CHECK_FALSE(HeadBeforeBody(*outfit, kBackTurned, 1));
  // Une direction que le fichier ne règle pas garde l'ordre ordinaire.
  constexpr std::size_t kUnlisted = 6;
  CHECK_FALSE(HeadBeforeBody(*outfit, kUnlisted, 1));
  CHECK(wardrobe.missing().empty());
}

TEST_CASE("Garde-robe : sans .imf, la tête reste devant ; illisible, il se signale",
          "[render][wardrobe][imf]") {
  TempDirectory client;
  MakeClient(client);
  {
    auto vfs = Vfs::Mount({.root = client.path(), .archives = {std::string(kSpriteArchive)}});
    REQUIRE(vfs.has_value());
    auto catalog = LoadSpriteCatalog(*vfs);
    REQUIRE(catalog.has_value());
    ActorWardrobe wardrobe(*vfs, std::move(*catalog));
    ActorOutfit* outfit = wardrobe.OutfitFor(Novice());
    REQUIRE(outfit != nullptr);
    CHECK_FALSE(HeadBeforeBody(*outfit, kFacing, 1));
    CHECK(wardrobe.missing().empty());
  }

  // Un fichier coupé après son en-tête.
  std::vector<std::uint8_t> truncated = BuildImf(IdleLayers());
  constexpr std::size_t kHeaderBytes = 12;
  truncated.resize(kHeaderBytes);
  WriteImfArchive(client, std::move(truncated));
  auto vfs = Vfs::Mount(
      {.root = client.path(), .archives = {std::string(kImfArchive), std::string(kSpriteArchive)}});
  REQUIRE(vfs.has_value());
  auto catalog = LoadSpriteCatalog(*vfs);
  REQUIRE(catalog.has_value());
  ActorWardrobe wardrobe(*vfs, std::move(*catalog));
  ActorOutfit* outfit = wardrobe.OutfitFor(Novice());
  REQUIRE(outfit != nullptr);
  CHECK_FALSE(HeadBeforeBody(*outfit, kFacing, 1));
  REQUIRE(wardrobe.missing().size() == 1);
  CHECK(wardrobe.missing()[0] == kNoviceImf);
}
