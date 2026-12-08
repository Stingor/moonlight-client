// LES MOTS D'UN REFUS DE L'ARMURERIE : chaque code connu a sa phrase, un code
// qu'une version plus récente du serveur ajouterait se dit sobrement, avec son
// numéro, et jamais par un texte vide ni par un nombre seul.

#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/armory.h"

#include "items/armory_words.h"

using moonclient::ArmoryRefusalText;
using ro::sim::ArmoryResult;

namespace {

// Le dernier code que ce client nomme, et deux codes qu'il ne connaît pas.
constexpr int kLastKnownResult = static_cast<int>(ArmoryResult::kLookAlready);
constexpr int kNextResult = kLastKnownResult + 1;
constexpr int kLastByte = 255;

[[nodiscard]] std::string TextOf(int code) {
  return ArmoryRefusalText(static_cast<ArmoryResult>(static_cast<std::uint8_t>(code)));
}

// Le texte d'un code que le client ne connaît pas.
[[nodiscard]] std::string UnknownText(int code) {
  return "L'armurerie a refusé ce geste (code " + std::to_string(code) + ").";
}

}  // namespace

TEST_CASE("Armurerie, refus : chaque code connu a sa phrase", "[app][armory][words]") {
  CHECK(ArmoryRefusalText(ArmoryResult::kOk).empty());
  for (int code = 1; code <= kLastKnownResult; ++code) {
    INFO("code " << code);
    const std::string text = TextOf(code);
    CHECK_FALSE(text.empty());
    CHECK(text != UnknownText(code));
    CHECK(text.find(std::to_string(code)) == std::string::npos);
  }
}

TEST_CASE("Armurerie, refus : un code inconnu dit qu'il y a eu refus, et lequel",
          "[app][armory][words]") {
  for (const int code : {kNextResult, kLastByte}) {
    INFO("code " << code);
    CHECK(TextOf(code) == UnknownText(code));
  }
}

TEST_CASE("Armurerie, refus : un item parti couvre aussi la case vide de l'Inventory",
          "[app][armory][words]") {
  const std::string text = ArmoryRefusalText(ArmoryResult::kItemGone);
  CHECK(text.find("case de l'Inventory") != std::string::npos);
  CHECK(text.find("n'existe plus") != std::string::npos);
}

TEST_CASE("Armurerie, refus : le verrou dit ce qu'il interdit", "[app][armory][words]") {
  const std::string text = ArmoryRefusalText(ArmoryResult::kSetLocked);
  CHECK(text.find("verrouillé") != std::string::npos);
  CHECK(text.find("déverrouillez") != std::string::npos);
}

TEST_CASE("Armurerie, garde-robe : un port dit sa place, ou qu'il n'a rien changé",
          "[app][armory][words]") {
  using ro::sim::ArmoryCommand;
  const moonclient::ArmorySubject subject{.look_name = "Ailes d'ange", .place_name = "Cape"};
  ro::sim::ArmoryVerdict verdict{.command = ArmoryCommand::kLookWear, .count = 1};
  CHECK(moonclient::ArmoryVerdictNotice(verdict, subject).text ==
        "« Ailes d'ange » est porté : Cape.");
  verdict.count = 0;
  CHECK(moonclient::ArmoryVerdictNotice(verdict, subject).text ==
        "« Ailes d'ange » y était déjà porté.");
  verdict = {.command = ArmoryCommand::kLookRemove, .count = 0};
  CHECK(moonclient::ArmoryVerdictNotice(verdict, subject).text ==
        "Cape : aucun look n'y était porté.");
}

TEST_CASE("Armurerie, garde-robe : un refus dit son sens pour le look", "[app][armory][words]") {
  using ro::sim::ArmoryCommand;
  const moonclient::ArmorySubject subject{.piece_name = "Ailes d'ange [1]"};
  const ro::sim::ArmoryVerdict bound{.command = ArmoryCommand::kLookUnlock,
                                     .result = ArmoryResult::kBound};
  const moonclient::ArmoryNotice notice = moonclient::ArmoryVerdictNotice(bound, subject);
  CHECK(notice.tone == ro::ui::ArmoryTone::kRefusal);
  CHECK(notice.text.find("Ailes d'ange [1]") != std::string::npos);
  CHECK(notice.text.find("ne débloque aucun look") != std::string::npos);
  // Le même refus, hors de la garde-robe, garde le texte d'une pièce.
  CHECK(ArmoryRefusalText(ArmoryResult::kBound).find("débloque") == std::string::npos);
}
