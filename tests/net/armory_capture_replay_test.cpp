// LE REJEU D'UNE CAPTURE RÉELLE de l'armurerie (étage 3).
//
// Le robot du serveur a joué une session entière contre le serveur d'essai —
// pièces et sets — et l'a écrite paquet par paquet, avec l'état que la base
// donnait après le dernier geste. Elle se rejoue ici dans `sim::Armory`, sans
// fenêtre ni socket : chaque trame du serveur doit se décoder, chaque commande
// du client trouver son verdict, et l'état d'arrivée être celui de la base.

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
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
using ro::test_support::TextCapture;

namespace {

constexpr std::string_view kCaptureFile = "armory_lot3.txt";
// Ce que la capture contient : ses gestes, et ce que le client a émis.
constexpr std::size_t kGestureCount = 24;
constexpr int kClientCommands = 22;
// Le set inconnu que le dernier refus vise.
constexpr std::uint32_t kUnknownSet = 999;
// La place de la cape, où le robot pose la capuche.
constexpr std::uint8_t kCapePlace = 2;

[[nodiscard]] std::string ReadCapture() {
  const std::filesystem::path path = std::filesystem::path(MOONCLIENT_CAPTURE_DIR) / kCaptureFile;
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file.good());
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

[[nodiscard]] bool Closing(const CaptureGesture& gesture) {
  return gesture.label.starts_with("fermer");
}

// Joue les gestes jusqu'à celui dont le libellé commence par `until`, exclu.
void PlayUntil(ArmoryReplay& replay, std::span<const CaptureGesture> gestures, std::size_t& next,
               std::string_view until) {
  while (next < gestures.size() && !gestures[next].label.starts_with(until)) {
    const auto played = replay.Play(gestures[next].segments);
    INFO(gestures[next].label);
    REQUIRE(played.has_value());
    ++next;
  }
  REQUIRE(next < gestures.size());
}

void PlayOne(ArmoryReplay& replay, std::span<const CaptureGesture> gestures, std::size_t& next) {
  INFO(gestures[next].label);
  REQUIRE(replay.Play(gestures[next].segments).has_value());
  ++next;
}

}  // namespace

TEST_CASE("Armurerie, rejeu : la capture du serveur d'essai rend l'état de sa base",
          "[net][armory][replay]") {
  const auto capture = ro::test_support::ParseTextCapture(ReadCapture());
  REQUIRE(capture.has_value());
  const std::span<const CaptureGesture> gestures = capture->gestures;
  REQUIRE(gestures.size() == kGestureCount);
  REQUIRE_FALSE(capture->expected_pieces.empty());
  REQUIRE(capture->expected_sets.size() == 1);

  Armory armory;
  ArmoryReplay replay(armory);
  std::size_t next = 0;

  // L'OUVERTURE : aucune pièce, aucun set, et les plafonds.
  PlayUntil(replay, gestures, next, "ranger l'");
  CHECK(armory.open());
  CHECK(armory.pieces().empty());
  CHECK(armory.sets().empty());
  CHECK(armory.max_pieces() > 0);
  CHECK(armory.max_sets() > 0);
  CHECK_FALSE(armory.list_incomplete());

  // LE PREMIER SET, créé vide, puis composé place par place.
  PlayUntil(replay, gestures, next, "créer le set");
  PlayOne(replay, gestures, next);
  REQUIRE(armory.sets().size() == 1);
  const std::uint16_t first = armory.sets()[0].set_no;
  CHECK(armory.sets()[0].name == "Capture");
  CHECK(armory.sets()[0].places.empty());
  CHECK(armory.sets()[0].job == ro::sim::kArmoryNoJob);
  PlayUntil(replay, gestures, next, "retirer la capuche, qu'un set");
  REQUIRE(armory.FindSet(first) != nullptr);
  CHECK(armory.FindSet(first)->places.size() == 3);

  // UNE PIÈCE QU'UN SET CITE garde sa ligne en sortant.
  PlayOne(replay, gestures, next);
  const std::span<const ro::sim::ArmorySetPlace> places = armory.FindSet(first)->places;
  const auto cape = std::ranges::find(places, kCapePlace, &ro::sim::ArmorySetPlace::place);
  REQUIRE(cape != places.end());
  const std::uint32_t hood = cape->piece_no;
  REQUIRE(armory.Find(hood) != nullptr);
  CHECK(armory.Find(hood)->where == ArmoryWhere::kOnMe);

  // PRENDRE LE SET : ses pièces rangées passent « sur moi ».
  PlayUntil(replay, gestures, next, "prendre le set");
  PlayOne(replay, gestures, next);
  for (const ro::sim::ArmorySetPlace& place : armory.FindSet(first)->places) {
    REQUIRE(armory.Find(place.piece_no) != nullptr);
    CHECK(armory.Find(place.piece_no)->where == ArmoryWhere::kOnMe);
  }
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->command == ArmoryCommand::kSetTake);
  CHECK(armory.last_verdict()->piece_no == first);

  // PRENDRE ET PORTER, en rangeant ce qu'il remplace : une pièce non
  // identifiée reste rangée et se compte dans `remaining`.
  PlayUntil(replay, gestures, next, "prendre et porter");
  PlayOne(replay, gestures, next);
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->command == ArmoryCommand::kSetWear);
  CHECK(armory.last_verdict()->result == ArmoryResult::kOk);
  CHECK((armory.last_verdict()->arg & ro::sim::kArmorySetWearStoresReplaced) != 0);
  CHECK(armory.last_verdict()->remaining > 0);

  // LE SET SUPPRIMÉ disparaît ; ses pièces restent.
  PlayUntil(replay, gestures, next, "supprimer");
  const std::size_t pieces_before = armory.pieces().size();
  PlayOne(replay, gestures, next);
  CHECK(armory.FindSet(first) == nullptr);
  CHECK(armory.pieces().size() == pieces_before);

  // LE REFUS d'un set inconnu ne change rien et porte son numéro.
  const std::uint32_t revision = armory.revision();
  PlayOne(replay, gestures, next);
  CHECK(armory.revision() == revision);
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->result == ArmoryResult::kNoSet);
  CHECK(armory.last_verdict()->piece_no == kUnknownSet);

  // L'ÉTAT FINAL, tel que la base le donnait.
  REQUIRE(next + 1 == gestures.size());
  REQUIRE(Closing(gestures[next]));
  CHECK(armory.orders().empty());
  CHECK(armory.pieces().size() == capture->expected_pieces.size());
  for (const ro::test_support::CapturedPiece& expected : capture->expected_pieces) {
    INFO("pièce " << expected.piece_no);
    const ro::sim::ArmoryPiece* const piece = armory.Find(expected.piece_no);
    REQUIRE(piece != nullptr);
    CHECK((piece->where == ArmoryWhere::kStored) == expected.stored);
    CHECK(piece->item.item_id == expected.item_id);
    CHECK(piece->item.refine_level == expected.refine);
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

  // LA FERMETURE, sans réponse, fait tout oublier.
  PlayOne(replay, gestures, next);
  CHECK_FALSE(armory.open());
  CHECK(armory.pieces().empty());
  CHECK(armory.sets().empty());
  CHECK(replay.tally().commands == kClientCommands);
  CHECK(replay.tally().ignored == 0);
}

TEST_CASE("Armurerie, rejeu : une capture en texte qui se contredit est refusée",
          "[net][armory][replay]") {
  // La longueur annoncée ment.
  CHECK_FALSE(ro::test_support::ParseTextCapture("S 0f83 7 830f06000100\n"));
  // L'opcode annoncé n'est pas celui des octets.
  CHECK_FALSE(ro::test_support::ParseTextCapture("S 0f82 6 830f06000100\n"));
  // Un sens inconnu, un octet impair.
  CHECK_FALSE(ro::test_support::ParseTextCapture("X 0f83 6 830f06000100\n"));
  CHECK_FALSE(ro::test_support::ParseTextCapture("S 0f83 6 830f0600010\n"));
  // Un état attendu illisible.
  CHECK_FALSE(ro::test_support::ParseTextCapture("#   pièce 1 : quelque part, objet 1\n"));

  const auto fine = ro::test_support::ParseTextCapture(
      "S 0f83 6 830f06000100\n# geste : supprimer\nC 0f7a 9 7a0f09000801000000\n");
  REQUIRE(fine.has_value());
  REQUIRE(fine->gestures.size() == 2);
  CHECK(fine->gestures[0].label.empty());
  CHECK(fine->gestures[1].label == "supprimer");
  REQUIRE(fine->gestures[1].segments.size() == 1);
  CHECK(fine->gestures[1].segments[0].direction == ro::test_support::CaptureDirection::kToServer);
}
