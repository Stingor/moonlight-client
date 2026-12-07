// LES LIGNES DU JOURNAL EN MOTS : le staff ne se nomme pas, ni les lignes
// qu'il cause ; une action inconnue se dit sobrement ; une ligne de style dit
// le verrou qui change, sinon la marque ; une place de costume se dit comme
// telle ; l'heure se lit jour et minute.

#include "items/armory_log_words.h"

#include <cstddef>
#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/armory_journal.h"
#include "ro/ui/armory_journal.h"
#include "ro/ui/armory_set_model.h"

using moonclient::ArmoryLogLineViewOf;
using ro::sim::ArmoryLogAction;
using ro::sim::ArmoryLogLine;

namespace {

constexpr std::uint8_t kBlue = static_cast<std::uint8_t>(ro::ui::ArmorySetHue::kBlue);
constexpr std::uint8_t kUnknownAction = 99;
constexpr std::uint16_t kPlaces = 3;
// La troisième place, à l'étage costume : `étage × 10 + place`.
constexpr std::uint8_t kThirdPlace = 2;
constexpr std::uint8_t kCostumeThirdSlot = 12;
constexpr std::uint32_t kDagger = 1201;
// « jj/mm HH:MM ».
constexpr std::size_t kWhenLength = 11;
constexpr std::uint32_t kSomeTimeUnixS = 1'790'000'000;

[[nodiscard]] ArmoryLogLine Line(ArmoryLogAction action) {
  ArmoryLogLine line;
  line.cursor = 1;
  line.action = static_cast<std::uint8_t>(action);
  line.char_name = "Lyra";
  return line;
}

[[nodiscard]] std::string Words(const ArmoryLogLine& line) {
  return ArmoryLogLineViewOf(line, {}).words;
}

}  // namespace

TEST_CASE("Journal en mots : le staff ne se nomme pas", "[app][armory][journal]") {
  CHECK(ArmoryLogLineViewOf(Line(ArmoryLogAction::kDeposit), {}).who == "Lyra");
  ArmoryLogLine restored = Line(ArmoryLogAction::kStaffRestored);
  restored.char_name.clear();
  CHECK(ArmoryLogLineViewOf(restored, {}).who == "le staff");
  // UNE LIGNE QU'IL CAUSE non plus.
  ArmoryLogLine caused = Line(ArmoryLogAction::kWithdraw);
  caused.cause = static_cast<std::uint8_t>(ArmoryLogAction::kStaffRestore);
  CHECK(ArmoryLogLineViewOf(caused, {}).who == "le staff");
}

TEST_CASE("Journal en mots : une action inconnue se dit sans son code", "[app][armory][journal]") {
  ArmoryLogLine line;
  line.action = kUnknownAction;
  CHECK(Words(line) == "Autre geste");
}

TEST_CASE("Journal en mots : le style dit le verrou qui change, sinon la marque",
          "[app][armory][journal]") {
  ArmoryLogLine line = Line(ArmoryLogAction::kSetStyle);
  line.detail = kBlue;
  SECTION("verrouillé") {
    line.amount = 1;
    CHECK(Words(line) == "Set verrouillé");
  }
  SECTION("déverrouillé") {
    line.amount = 0;
    line.amount_left = ro::sim::kArmoryLogWasLockedBit;
    CHECK(Words(line) == "Set déverrouillé");
  }
  SECTION("le verrou tel quel : la marque") {
    line.amount = 1;
    line.amount_left = ro::sim::kArmoryLogWasLockedBit;
    CHECK(Words(line) == std::string("Marque : ") + ro::ui::ArmorySetHueLabel(kBlue));
  }
}

TEST_CASE("Journal en mots : un set fait de ce qui était porté, une place de costume",
          "[app][armory][journal]") {
  ArmoryLogLine created = Line(ArmoryLogAction::kSetCreate);
  created.amount = kPlaces;
  CHECK(Words(created) == "Set créé : 3 place(s)");
  created.detail = ro::sim::kArmoryLogFromWornBit;
  CHECK(Words(created) == "Set créé depuis ce qui était porté : 3 place(s)");

  ArmoryLogLine placed = Line(ArmoryLogAction::kSetPlace);
  placed.slot = kThirdPlace;
  CHECK(Words(placed) == std::string("Posée au set : ") + ro::ui::ArmoryPlaceLabel(kThirdPlace));
  placed.slot = kCostumeThirdSlot;
  CHECK(Words(placed) ==
        std::string("Posée au set, costume : ") + ro::ui::ArmoryPlaceLabel(kThirdPlace));
}

TEST_CASE("Journal en mots : la pièce, et l'heure jour et minute", "[app][armory][journal]") {
  ArmoryLogLine line = Line(ArmoryLogAction::kDeposit);
  CHECK(ArmoryLogLineViewOf(line, {}).item.empty());
  line.item.item_id = kDagger;
  CHECK_FALSE(ArmoryLogLineViewOf(line, {}).item.empty());

  const std::string when = moonclient::ArmoryLogWhen(kSomeTimeUnixS);
  REQUIRE(when.size() == kWhenLength);
  CHECK(when[2] == '/');
  CHECK(when[5] == ' ');
  CHECK(when[8] == ':');
}
