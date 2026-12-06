// LE REJEU D'UNE CAPTURE RÉELLE de l'étoile des favoris et de la copie d'un
// set (étage 3).
//
// Le robot du serveur a rangé une épée favorite et une capuche, posé et ôté
// leurs étoiles, composé un set puis l'a copié, essuyé deux refus, et écrit
// la session paquet par paquet, avec l'état que la base donnait ensuite. Elle
// se rejoue ici dans `sim::Armory`, sans fenêtre ni socket : chaque trame du
// serveur doit se décoder, chaque commande trouver son verdict — l'étoile par
// sa pièce —, et l'état d'arrivée être celui de la base, étoiles comprises.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/world_update.h"
#include "ro/sim/armory.h"

#include "support/armory_capture.h"
#include "support/armory_text_capture.h"

#ifndef MOONCLIENT_CAPTURE_DIR
#define MOONCLIENT_CAPTURE_DIR "tests/net/captures"
#endif

using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::sim::ArmoryWhere;
using ro::test_support::ArmoryReplay;
using ro::test_support::CaptureGesture;

namespace {

constexpr std::string_view kCaptureFile = "armory_lot19a.txt";
// Ce que la capture contient : ses gestes, ses paquets, ceux que le client a
// émis, et ses commandes d'armurerie.
constexpr std::size_t kGestureCount = 18;
constexpr std::size_t kPacketCount = 242;
constexpr std::size_t kClientPackets = 22;
constexpr int kClientCommands = 16;
// L'épée et la capuche, dans l'ordre où elles entrent.
constexpr std::uint32_t kSword = 1;
constexpr std::uint32_t kHood = 2;
// Le set composé, et sa copie.
constexpr std::uint16_t kStars = 1;
constexpr std::uint16_t kStarsCopy = 2;
// Les cibles des deux refus.
constexpr std::uint32_t kUnknownSet = 999;
constexpr std::uint32_t kUnknownPiece = 999'999;

[[nodiscard]] std::string ReadCapture() {
  const std::filesystem::path path = std::filesystem::path(MOONCLIENT_CAPTURE_DIR) / kCaptureFile;
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file.good());
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// Joue le geste suivant, dont le libellé doit commencer par `label`.
void PlayNext(ArmoryReplay& replay, std::span<const CaptureGesture> gestures, std::size_t& next,
              std::string_view label) {
  REQUIRE(next < gestures.size());
  INFO(gestures[next].label);
  REQUIRE(gestures[next].label.starts_with(label));
  REQUIRE(replay.Play(gestures[next].segments).has_value());
  ++next;
}

[[nodiscard]] bool Starred(const Armory& armory, std::uint32_t piece_no) {
  const ro::sim::ArmoryPiece* const piece = armory.Find(piece_no);
  REQUIRE(piece != nullptr);
  return piece->item.favorite;
}

// Le dernier verdict est celui de `command`, jugé `result`, et plus rien
// n'attend.
void CheckVerdict(const Armory& armory, ArmoryCommand command, ArmoryResult result) {
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->command == command);
  CHECK(armory.last_verdict()->result == result);
  CHECK(armory.orders().empty());
}

}  // namespace

TEST_CASE("Armurerie, rejeu : l'étoile et la copie d'un set rendent l'état de la base",
          "[net][armory][replay][favorites]") {
  const auto capture = ro::test_support::ParseTextCapture(ReadCapture());
  REQUIRE(capture.has_value());
  const std::span<const CaptureGesture> gestures = capture->gestures;
  REQUIRE(gestures.size() == kGestureCount);
  std::size_t packets = 0;
  std::size_t sent = 0;
  for (const CaptureGesture& gesture : gestures) {
    packets += gesture.segments.size();
    sent += static_cast<std::size_t>(
        std::ranges::count(gesture.segments, ro::test_support::CaptureDirection::kToServer,
                           &ro::test_support::CaptureSegment::direction));
  }
  CHECK(packets == kPacketCount);
  CHECK(sent == kClientPackets);
  REQUIRE(capture->expected_pieces.size() == 2);
  REQUIRE(capture->expected_sets.size() == 2);

  Armory armory;
  ArmoryReplay replay(armory);
  std::size_t next = 0;
  // L'entrée en carte et les règles du serveur, puis l'ouverture.
  REQUIRE(replay.Play(gestures[next].segments).has_value());
  ++next;
  PlayNext(replay, gestures, next, "annoncer");
  PlayNext(replay, gestures, next, "ouvrir");
  CHECK(armory.open());
  CHECK(armory.pieces().empty());

  // L'ÉPÉE FAVORITE DU SAC ENTRE ÉTOILÉE ; la capuche, sans étoile.
  PlayNext(replay, gestures, next, "ranger l'épée");
  CHECK(Starred(armory, kSword));
  PlayNext(replay, gestures, next, "ranger la capuche");
  CHECK_FALSE(Starred(armory, kHood));

  // L'ÉTOILE D'UNE PIÈCE RANGÉE : sa ligne change, puis le verdict rend la
  // pièce et lève la commande.
  PlayNext(replay, gestures, next, "étoiler la capuche");
  CHECK(Starred(armory, kHood));
  CheckVerdict(armory, ArmoryCommand::kFavorite, ArmoryResult::kOk);
  CHECK(armory.last_verdict()->piece_no == kHood);

  // DÉJÀ ÉTOILÉE : le verdict seul, et rien ne change.
  const std::uint32_t revision = armory.revision();
  PlayNext(replay, gestures, next, "l'étoiler encore");
  CHECK(armory.revision() == revision);
  CHECK(Starred(armory, kHood));
  CheckVerdict(armory, ArmoryCommand::kFavorite, ArmoryResult::kOk);

  PlayNext(replay, gestures, next, "ôter l'étoile");
  CHECK_FALSE(Starred(armory, kSword));
  CheckVerdict(armory, ArmoryCommand::kFavorite, ArmoryResult::kOk);
  CHECK(armory.last_verdict()->arg == 0);

  // LE SET, puis l'épée qu'il cite sort.
  PlayNext(replay, gestures, next, "créer le set");
  PlayNext(replay, gestures, next, "poser l'épée");
  PlayNext(replay, gestures, next, "poser la capuche");
  REQUIRE(armory.FindSet(kStars) != nullptr);
  CHECK(armory.FindSet(kStars)->places.size() == 2);
  PlayNext(replay, gestures, next, "retirer l'épée");
  REQUIRE(armory.Find(kSword) != nullptr);
  CHECK(armory.Find(kSword)->where == ArmoryWhere::kOnMe);

  // L'ÉTOILE D'UNE PIÈCE SUR MOI : celle du sac change (`0x0908`, étrangère à
  // l'armurerie), puis sa ligne.
  PlayNext(replay, gestures, next, "étoiler l'épée au sac");
  CHECK(Starred(armory, kSword));
  CHECK(armory.Find(kSword)->where == ArmoryWhere::kOnMe);
  CheckVerdict(armory, ArmoryCommand::kFavorite, ArmoryResult::kOk);
  PlayNext(replay, gestures, next, "la ranger");
  CHECK(Starred(armory, kSword));
  CHECK(armory.Find(kSword)->where == ArmoryWhere::kStored);

  // LA COPIE prend la dernière place de la grille, avec les places du set.
  PlayNext(replay, gestures, next, "copier");
  CheckVerdict(armory, ArmoryCommand::kSetCopy, ArmoryResult::kOk);
  CHECK(armory.last_verdict()->arg == kStars);
  CHECK(armory.last_verdict()->piece_no == kStarsCopy);
  CHECK(armory.last_verdict()->count == 2);
  const ro::sim::ArmorySet* const copy = armory.FindSet(kStarsCopy);
  REQUIRE(copy != nullptr);
  CHECK(copy->name == "Etoiles (copie)");
  CHECK(copy->places.size() == armory.FindSet(kStars)->places.size());
  CHECK(copy->order > armory.FindSet(kStars)->order);

  // LES DEUX REFUS lèvent leur commande : la copie par le set visé, l'étoile
  // par la pièce que le verdict rend.
  PlayNext(replay, gestures, next, "un refus : copier");
  CheckVerdict(armory, ArmoryCommand::kSetCopy, ArmoryResult::kNoSet);
  CHECK(armory.last_verdict()->arg == kUnknownSet);
  CHECK(armory.last_verdict()->piece_no == 0);
  PlayNext(replay, gestures, next, "un refus : étoiler");
  CheckVerdict(armory, ArmoryCommand::kFavorite, ArmoryResult::kNoPiece);
  CHECK(armory.last_verdict()->piece_no == kUnknownPiece);

  // L'ÉTAT FINAL, tel que la base le donnait.
  REQUIRE(next + 1 == gestures.size());
  CHECK(armory.pieces().size() == capture->expected_pieces.size());
  for (const ro::test_support::CapturedPiece& expected : capture->expected_pieces) {
    INFO("pièce " << expected.piece_no);
    const ro::sim::ArmoryPiece* const piece = armory.Find(expected.piece_no);
    REQUIRE(piece != nullptr);
    CHECK((piece->where == ArmoryWhere::kStored) == expected.stored);
    CHECK(piece->item.item_id == expected.item_id);
    CHECK(piece->item.refine_level == expected.refine);
    CHECK(piece->item.favorite == expected.favorite);
  }
  CHECK(armory.sets().size() == capture->expected_sets.size());
  for (const ro::test_support::CapturedSet& expected : capture->expected_sets) {
    INFO("set " << expected.set_no);
    const ro::sim::ArmorySet* const set = armory.FindSet(expected.set_no);
    REQUIRE(set != nullptr);
    CHECK(set->name == expected.name);
    CHECK(static_cast<int>(set->kind) == expected.kind);
    CHECK(static_cast<int>(set->job) == expected.job);
    REQUIRE(set->places.size() == expected.places.size());
    for (const ro::sim::ArmorySetPlace& place : set->places) {
      const auto slot = static_cast<int>(ro::sim::ArmorySetSlot(place.layer, place.place));
      REQUIRE(expected.places.contains(slot));
      CHECK(expected.places.at(slot) == place.piece_no);
    }
  }

  // LA FERMETURE, sans réponse.
  PlayNext(replay, gestures, next, "fermer");
  CHECK_FALSE(armory.open());
  CHECK(replay.tally().commands == kClientCommands);
  CHECK(replay.tally().ignored == 0);
}

TEST_CASE("Armurerie, rejeu : une pièce attendue dit son étoile", "[net][armory][replay]") {
  const auto starred = ro::test_support::ParseTextCapture(
      "#   pièce 1 : rangée, objet 1101, +7, étoilée\n#   pièce 2 : sortie, objet 2501, +1\n");
  REQUIRE(starred.has_value());
  REQUIRE(starred->expected_pieces.size() == 2);
  CHECK(starred->expected_pieces[0].favorite);
  CHECK(starred->expected_pieces[0].refine == 7);
  CHECK_FALSE(starred->expected_pieces[1].favorite);
}
