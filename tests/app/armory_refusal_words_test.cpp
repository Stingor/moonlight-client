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
constexpr int kLastKnownResult = static_cast<int>(ArmoryResult::kSetLocked);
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
