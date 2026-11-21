#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include <imgui.h>

#include "ro/ui/skin_art.h"

namespace ro::ui {

// LA PRÉPARATION D'UNE PARTIE, dessinée dans l'image du jeu : le premier bolt
// parmi les trois (D2), l'aide des contrôles avec les lettres que porte le
// clavier du joueur (U10), et « Partir », grisé avec la raison du refus tant
// que la garde d'entrée refuse (U3).
//
// AVEC LA MÉTA (`meta`), ELLE DEVIENT L'ACCUEIL DU MODE (Q1) : deux onglets,
// « Partie libre » (le bolt, la Cursed Water et son bonus, le résumé du
// départ acheté) et « Défi de la semaine » (sa semaine, le temps qui reste, le
// bolt imposé, le départ neutre, le meilleur score) ; en pied le solde et
// quatre boutons qui ouvrent l'Église, la Kafra, le Codex et les records.
// Sans méta, la préparation reste celle d'avant.
//
// AVEC LE CLASSEMENT OUVERT PAR LE SERVEUR (`meta->ranking`, Q2, Q4, Q6), un
// troisième onglet « Partie classée » (départ neutre, le bolt au choix, la
// graine du serveur, le meilleur rang du joueur), la ligne « Classé si le
// serveur répond » au défi, la ligne d'état « Classement en ligne » sous les
// onglets, un cinquième bouton « Classement » et, en pied, le compteur des
// résultats en attente d'envoi (le personnage et la date de chacun au survol).
// 🔴 Sans `ranking`, AUCUN de ces éléments ne paraît : pas de « hors ligne »
// pour le joueur d'un serveur qui ne classe pas.
//
// L'ARÈNE (Q6, Q7) : la partie libre choisit la sienne parmi celles que `app`
// propose ; le défi et la partie classée nomment celle où ils se jouent, sans
// choix. Une seule arène proposée se nomme sans choix elle aussi.
//
// LA CLASSE : la même dans tous les onglets, choisie dans chacun ; une seule
// classe proposée ne se montre pas.
//
// Touches, fenêtre au premier plan : Tab change d'onglet, Entrée part.

// Un bolt proposé, déjà résolu par `app`.
struct SurvivorsBoltChoice {
  std::uint16_t skill_id = 0;
  ImTextureID icon = 0;
  const char* name = "";         // nom affiché, tiré des tables du jeu
  const char* description = "";  // ⚠ EN FRANÇAIS, marqué par `TrText` : traduit ici
};

enum class SurvivorsBoardTab : std::uint8_t { kFree, kChallenge, kRanked };

// Une arène proposée, déjà nommée par `app`.
struct SurvivorsArenaChoice {
  std::uint16_t arena_id = 0;
  const char* name = "";  // ⚠ EN UTF-8, déjà dans la langue du joueur
};
// Une classe proposée à l'accueil. Verrouillée, elle se montre grisée, avec ce
// qui la débloque.
struct SurvivorsClassChoice {
  std::uint16_t class_id = 0;
  const char* name = "";  // ⚠ EN UTF-8, déjà dans la langue du joueur
  bool locked = false;
  const char* unlock_hint = "";  // ⚠ EN UTF-8, déjà dans la langue du joueur
};
// Les lieux de la méta qu'ouvre l'accueil.
enum class SurvivorsMetaPlace : std::uint8_t { kChurch, kKafra, kCodex, kRecords };

// Un résultat de partie classée gardé au carnet, pas encore compté.
struct SurvivorsPendingRow {
  const char* character = "";  // le nom du personnage, jamais traduit
  std::int64_t ended_at_utc_s = 0;
};

// Ce que l'accueil montre du classement, présent seulement quand le serveur
// l'a ouvert pour ces règles.
struct SurvivorsPrepareRanking {
  // Faux tant que la page de la classe n'est pas tenue : son rang n'est pas su.
  bool best_known = false;
  int best_rank = 0;  // su, 0 : aucune partie acceptée sur le tableau classé
  std::uint64_t best_score = 0;
  // La raison qui grise l'onglet classé, dite au survol. ⚠ EN FRANÇAIS,
  // marquée par `TrText` ; nulle quand l'onglet s'ouvre.
  const char* refusal = nullptr;
  std::span<const SurvivorsPendingRow> pending;
};

// Ce que l'accueil montre de la méta, déjà calculé par `app`.
struct SurvivorsPrepareMeta {
  SurvivorsBoardTab board = SurvivorsBoardTab::kFree;
  std::uint64_t zeny = 0;  // le solde
  // Partie libre.
  int cursed_water = 0;               // le rang choisi
  int most_cursed_water = 0;          // 0 : aucune fiole
  int cursed_water_bonus_pct = 0;     // le score et les Zeny majorés au rang choisi
  bool without_minimap = false;       // partir sans minimap
  int without_minimap_bonus_pct = 0;  // les Zeny majorés sans elle
  // Le choix de niveau dit les combos et les évolutions de chaque offre ; décochée,
  // la partie part sans eux ni objectif, et ses Zeny se majorent.
  bool recipe_hints_shown = true;
  int without_recipe_hints_bonus_pct = 0;
  // Les piliers du butin au sol ; décochée, la partie part sans eux, et ses
  // Zeny se majorent.
  bool pillars_shown = true;
  int without_pillars_bonus_pct = 0;
  int blessing_ranks = 0;  // les rangs bénis, toutes Bénédictions confondues
  int lives = 0;
  int charges = 0;  // les charges Kafra par partie, tous services confondus
  // Défi de la semaine.
  int week_year = 0;
  int week_number = 0;
  std::int64_t week_left_s = 0;  // jusqu'au lundi 00:00 UTC
  SurvivorsBoltChoice challenge_bolt;
  std::optional<std::uint64_t> week_best_score;
  std::optional<SurvivorsPrepareRanking> ranking;
  // Les arènes et la retenue, que tous les onglets partagent : chacune a son
  // tableau classé et son défi.
  std::span<const SurvivorsArenaChoice> arenas;
  std::uint16_t arena_id = 0;
  // Les classes et la retenue, que tous les onglets partagent.
  std::span<const SurvivorsClassChoice> classes;
  std::uint16_t class_id = 0;
};

// LE SALON DU GROUPE, dans l'accueil. `shown` : le serveur tient la coop.
struct SurvivorsPrepareCoopMember {
  const char* name = "";
  bool ready = false;
  // Ce qu'il a choisi, déjà dans la langue du joueur ; nuls tant qu'il n'a rien annoncé.
  const char* class_title = nullptr;
  const char* skill_name = nullptr;
};
struct SurvivorsPrepareCoop {
  bool shown = false;
  bool in_lobby = false;
  bool ready = false;
  std::span<const SurvivorsPrepareCoopMember> members;
  // Ce qui empêche de partir, ligne à ligne. ⚠ EN FRANÇAIS, marqué, traduit au dessin.
  std::span<const char* const> refusals;
};

struct SurvivorsPrepareView {
  // La raison du refus d'entrée. ⚠ EN FRANÇAIS, marquée par `TrText` ; nulle
  // quand la partie peut commencer.
  const char* refusal = nullptr;
  // Les lettres aux places de W, A, S et D sur le clavier du joueur.
  const char* key_north = "W";
  const char* key_west = "A";
  const char* key_south = "S";
  const char* key_east = "D";
  std::optional<SurvivorsPrepareMeta> meta;
  SurvivorsPrepareCoop coop;
};

struct SurvivorsPrepareState {
  bool open = false;
};

struct SurvivorsPrepareAsk {
  std::optional<SurvivorsBoardTab> choose_board;
  // L'arène de tous les onglets.
  std::optional<std::uint16_t> choose_arena_id;
  // La classe de tous les onglets, jamais une classe verrouillée.
  std::optional<std::uint16_t> choose_class_id;
  std::optional<int> choose_cursed_water;
  std::optional<bool> choose_without_minimap;
  std::optional<bool> choose_recipe_hints_shown;
  std::optional<bool> choose_pillars_shown;
  std::optional<SurvivorsMetaPlace> open_place;
  bool open_ranking = false;  // le classement mondial
  bool start = false;
  bool coop_enter = false;
  bool coop_ready = false;
  bool coop_leave = false;
};

inline constexpr const char* kSurvivorsPrepareId = "survivors_prepare";

[[nodiscard]] SurvivorsPrepareAsk DrawSurvivorsPrepareWindow(SurvivorsPrepareState& state,
                                                             const SurvivorsPrepareView& view,
                                                             const SkinArt& art);

}  // namespace ro::ui
