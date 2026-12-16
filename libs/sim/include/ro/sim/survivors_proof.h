#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_state.h"

namespace ro::sim {

// ── LA PREUVE D'UNE PARTIE CLASSÉE : SON JOURNAL REJOUÉ ─────────────────────
//
// Le serveur range d'une partie ce qu'elle a DIT d'elle-même : son tableau, la
// graine de son jeton et les composantes de sa fin. Le journal rejoué dit ce
// qu'elle a ÉTÉ. `ProveSurvivorsRun` confronte les deux : une partie forgée ne
// survit pas au rejeu, une partie jouée oui.
//
// Une fonction pure : ni horloge, ni fichier. Elle ne juge que la version de
// règles qu'on lui passe, parce qu'un journal ne se rejoue que contre les
// règles qui l'ont produit.

// Ce que le serveur a rangé d'une partie.
struct SurvivorsRunClaim {
  std::uint16_t ruleset = 0;
  std::uint16_t arena_id = 0;
  std::uint16_t class_id = 0;
  // Le défi de la semaine ; faux : la partie classée.
  bool challenge = false;
  // Le temps de Nuit dit, en pas : la partie est au tableau de la Nuit. 0 : elle
  // n'en a pas, et son journal n'en ouvre aucune.
  std::uint32_t night_steps = 0;
  // La graine du jeton.
  std::uint64_t seed = 0;
  // L'heure du jeton, à l'horloge du serveur : elle dit la semaine d'un défi.
  std::int64_t issued_at_utc_s = 0;
  // Ce que la fin de partie a dit, taille du journal comprise.
  SurvivorsEndComponents components;
  [[nodiscard]] bool operator==(const SurvivorsRunClaim&) const = default;
};

enum class SurvivorsProofVerdict : std::uint8_t {
  kProven,     // le rejeu redonne la partie dite
  kRefuted,    // le journal ne se lit pas, ne se rejoue pas, ou dit autre chose
  kNotJudged,  // la partie est d'une autre version de règles que celles passées
};

// Ce qui réfute une partie.
enum class SurvivorsProofFlaw : std::uint8_t {
  kNone,
  kUnreadableJournal,  // le journal ne se décode pas
  kOtherRuleset,       // le journal n'est pas de la version dite
  kUnrankedBoard,      // la classe ou l'arène dite ne se classe pas
  kOtherStart,         // le départ n'est pas celui du tableau et de sa graine
  kUnplayable,         // le rejeu refuse le journal
  kUnfinished,         // la partie rejouée n'a pas d'issue qui se classe
  kOtherTally,         // le rejeu donne d'autres composantes que celles dites
  kOtherNight,         // la Nuit rejouée n'est pas celle dite, ou ne l'était pas
};

struct SurvivorsProof {
  SurvivorsProofVerdict verdict = SurvivorsProofVerdict::kNotJudged;
  SurvivorsProofFlaw flaw = SurvivorsProofFlaw::kNone;
  // Ce qui réfute, en clair, pour le journal du vérificateur ; vide sinon.
  std::string detail;
  // Le bilan du rejeu, dès qu'il a abouti : prouvée ou non.
  std::optional<SurvivorsTally> tally;
};

// Dans l'ordre : la version dite n'est pas celle de `rules` (kNotJudged) ; le
// journal ne se décode pas ; il est d'une autre version que celle dite ; la
// classe dite est inconnue ou ne joue qu'en partie libre, ou l'arène dite ne
// se classe pas ; le départ du journal n'est pas `RankedStartOf` de la graine
// dite, ou `WeekChallengeStart` de la semaine de `issued_at_utc_s` dont la
// graine est celle dite ; le rejeu refuse le journal ; la partie rejouée
// n'est ni tombée, ni survivante, ni victorieuse ; ses composantes ne sont pas
// celles dites, taille du journal comprise ; son temps de Nuit n'est pas celui
// dit. Une partie classée ou de défi qui a continué dans la Nuit est donc
// réfutée : son score s'est arrêté à la victoire.
[[nodiscard]] SurvivorsProof ProveSurvivorsRun(const SurvivorsRules& rules,
                                               const SurvivorsRunClaim& claim,
                                               std::span<const std::uint8_t> journal_bytes);

}  // namespace ro::sim
