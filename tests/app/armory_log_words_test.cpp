// LES LIGNES DU JOURNAL EN MOTS : le staff ne se nomme pas, ni les lignes
// qu'il cause ; une action inconnue se dit sobrement ; une ligne de style dit
// le verrou qui change, sinon la marque ; une place de costume se dit comme
// telle ; l'heure se lit jour et minute, au fuseau local, et dit l'année
// quand ce n'est pas l'année courante.

#include "items/armory_log_words.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <optional>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/console.h"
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
constexpr std::time_t kDayS = 86'400;
constexpr std::time_t kHundredDaysS = 100 * kDayS;
constexpr std::time_t kYearS = 366 * kDayS;

// UN FUSEAU IMPOSÉ le temps d'un essai, par `TZ` ; l'ancien revient après.
class ZoneForTest {
 public:
  explicit ZoneForTest(const char* zone) : saved_(ro::core::Environment("TZ")) { Set(zone); }
  ~ZoneForTest() { Set(saved_.has_value() ? saved_->c_str() : nullptr); }
  ZoneForTest(const ZoneForTest&) = delete;
  ZoneForTest& operator=(const ZoneForTest&) = delete;
  ZoneForTest(ZoneForTest&&) = delete;
  ZoneForTest& operator=(ZoneForTest&&) = delete;

 private:
  // `nullptr` retire la variable : le fuseau du système revient.
  static void Set(const char* zone) {
#ifdef _WIN32
    static_cast<void>(_putenv_s("TZ", zone != nullptr ? zone : ""));
    _tzset();
#else
    if (zone != nullptr) {
      static_cast<void>(setenv("TZ", zone, 1));
    } else {
      static_cast<void>(unsetenv("TZ"));
    }
    tzset();
#endif
  }

  std::optional<std::string> saved_;
};

[[nodiscard]] ArmoryLogLine Line(ArmoryLogAction action) {
  ArmoryLogLine line;
  line.cursor = 1;
  line.action = static_cast<std::uint8_t>(action);
  line.char_name = "Lyra";
  return line;
}

[[nodiscard]] std::string Words(const ArmoryLogLine& line) {
  return ArmoryLogLineViewOf(line, {}, kSomeTimeUnixS).words;
}

}  // namespace

TEST_CASE("Journal en mots : le staff ne se nomme pas", "[app][armory][journal]") {
  CHECK(ArmoryLogLineViewOf(Line(ArmoryLogAction::kDeposit), {}, kSomeTimeUnixS).who == "Lyra");
  ArmoryLogLine restored = Line(ArmoryLogAction::kStaffRestored);
  restored.char_name.clear();
  CHECK(ArmoryLogLineViewOf(restored, {}, kSomeTimeUnixS).who == "le staff");
  // UNE LIGNE QU'IL CAUSE non plus.
  ArmoryLogLine caused = Line(ArmoryLogAction::kWithdraw);
  caused.cause = static_cast<std::uint8_t>(ArmoryLogAction::kStaffRestore);
  CHECK(ArmoryLogLineViewOf(caused, {}, kSomeTimeUnixS).who == "le staff");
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
  CHECK(ArmoryLogLineViewOf(line, {}, kSomeTimeUnixS).item.empty());
  line.item.item_id = kDagger;
  CHECK_FALSE(ArmoryLogLineViewOf(line, {}, kSomeTimeUnixS).item.empty());

  const std::string when = moonclient::ArmoryLogWhen(kSomeTimeUnixS, kSomeTimeUnixS);
  REQUIRE(when.size() == kWhenLength);
  CHECK(when[2] == '/');
  CHECK(when[5] == ' ');
  CHECK(when[8] == ':');
}

TEST_CASE("Journal en mots : l'heure est celle du fuseau local", "[app][armory][journal]") {
  // 1 790 000 000 s : le 21/09/2026 à 14:13 UTC.
  {
    const ZoneForTest east("AAA-3");
    CHECK(moonclient::ArmoryLogWhen(kSomeTimeUnixS, kSomeTimeUnixS) == "21/09 17:13");
  }
  {
    const ZoneForTest west("BBB+5");
    CHECK(moonclient::ArmoryLogWhen(kSomeTimeUnixS, kSomeTimeUnixS) == "21/09 09:13");
  }
}

TEST_CASE("Journal en mots : une autre année que l'année courante se dit",
          "[app][armory][journal]") {
  const ZoneForTest utc("UTC0");
  CHECK(moonclient::ArmoryLogWhen(kSomeTimeUnixS, kSomeTimeUnixS + kHundredDaysS) == "21/09 14:13");
  CHECK(moonclient::ArmoryLogWhen(kSomeTimeUnixS, kSomeTimeUnixS + kYearS) == "21/09/2026 14:13");
  CHECK(moonclient::ArmoryLogWhen(kSomeTimeUnixS, kSomeTimeUnixS - kYearS) == "21/09/2026 14:13");
}
