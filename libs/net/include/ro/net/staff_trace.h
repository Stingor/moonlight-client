#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "ro/net/connection.h"

namespace ro::net {

// LE TRACEUR DU STAFF (`ZC_MOONLIGHT_STAFF_TRACE 0x0F6E`) : une variable ou une
// quête vient de changer chez ce membre du staff, et le serveur dit sa valeur
// avant et après, d'où vient le changement, et quel PNJ l'a fait. De quoi
// suivre un script pas à pas.
//
// 🔴 LE SERVEUR GARDE LA PORTE : il n'en envoie qu'à une session vérifiée, d'un
// groupe du staff, qui a allumé la famille dans le réglage `kSettingStaffTrace`.
// Le client ne fait que lire, et ne montre que sous le même droit.
//
// Disposition (`moonlight/src/map/packets_struct.hpp`) : l'en-tête engendré
// `ZcMoonlightStaffTrace`, puis cinq textes terminés chacun par un zéro — le
// nom de la variable, sa valeur avant, sa valeur après, le nom unique du PNJ,
// la fonction de script en cours.

// LES FAMILLES DU RÉGLAGE, un bit chacune. ⚠ CONTRAT avec le serveur
// (`e_moonlight_staff_trace`) : on n'en ajoute qu'à la suite.
inline constexpr std::uint8_t kStaffTraceQuests = 0x01;     // setquest, completequest…
inline constexpr std::uint8_t kStaffTracePermanent = 0x02;  // `var`, `#var`, `##var`
inline constexpr std::uint8_t kStaffTraceTemporary = 0x04;  // `@var`
inline constexpr std::uint8_t kStaffTraceNpc = 0x08;        // `.var` et `'var`
inline constexpr std::uint8_t kStaffTraceAll = 0x0F;

// Ce qu'annonce une trame. ⚠ Valeurs sur le fil.
enum class StaffTraceKind : std::uint8_t {
  kVariable = 1,
  kQuest = 2,
  // Des annonces tues par le plafond par seconde du serveur ; leur nombre
  // est dans `before_num`.
  kDropped = 3,
};

// La portée d'une variable, lue par le serveur à son préfixe. ⚠ Valeurs sur le fil.
enum class StaffTraceScope : std::uint8_t {
  kNone = 0,
  kCharacter = 1,  // `var`
  kAccount = 2,    // `#var`
  kGlobal = 3,     // `##var`
  kTemporary = 4,  // `@var`
  kNpc = 5,        // `.var`
  kInstance = 6,   // `'var`
};

// D'où vient le changement. ⚠ Valeurs sur le fil.
enum class StaffTraceSource : std::uint8_t {
  kServer = 0,
  kScript = 1,
  kCommand = 2,
};

// L'état d'une quête dans une annonce : celui du journal, ou absente.
inline constexpr std::int64_t kStaffTraceQuestAbsent = -1;
inline constexpr std::int64_t kStaffTraceQuestInactive = 0;
inline constexpr std::int64_t kStaffTraceQuestActive = 1;
inline constexpr std::int64_t kStaffTraceQuestComplete = 2;

// UNE ANNONCE, telle que le serveur l'a dite, textes en UTF-8.
struct StaffTraceNotice {
  StaffTraceKind kind = StaffTraceKind::kVariable;
  StaffTraceScope scope = StaffTraceScope::kNone;
  StaffTraceSource source = StaffTraceSource::kServer;
  // Vrai pour une variable chaîne : ses valeurs sont les textes, pas les nombres.
  bool is_string = false;
  // Le PNJ dont le script tourne, zéro hors script.
  std::uint32_t npc_id = 0;
  // L'indice dans un tableau, zéro pour un scalaire.
  std::uint32_t array_index = 0;
  std::int32_t quest_id = 0;
  // Un entier, ou l'état d'une quête (`kStaffTraceQuest*`), ou le nombre tu.
  std::int64_t before_num = 0;
  std::int64_t after_num = 0;
  std::string variable_name;
  std::string before_text;
  std::string after_text;
  std::string npc_name;
  std::string function_name;
};

// Rend l'annonce, s'il s'agit de ce paquet et qu'il se lit en entier ; rien
// sinon. ⚠ TOUT OU RIEN : un texte tronqué ne rend pas une annonce à moitié
// lue, qui ferait croire à une valeur que le script n'a jamais posée.
[[nodiscard]] std::optional<StaffTraceNotice> ReadStaffTrace(const Frame& frame);

// Vrai si la trame est ce paquet, lisible ou non.
[[nodiscard]] bool IsStaffTraceFrame(const Frame& frame) noexcept;

}  // namespace ro::net
