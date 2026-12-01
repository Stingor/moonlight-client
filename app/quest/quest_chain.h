#pragma once

// LE PARCOURS D'UNE AFFICHE RECOMMANDÉE : les quêtes d'un contenu, rangées en
// LIGNES comme un plan de métro, et l'état de chacune pour un personnage.
//
// Une ligne est une suite d'ARRÊTS ; un arrêt tient une ou plusieurs étapes que
// le joueur fait dans l'ordre qu'il veut. Ce qu'une étape demande est dit par
// `after` et `needs`, indépendamment des lignes : une étape peut attendre une
// étape d'une autre ligne (une CORRESPONDANCE), voire d'une autre affiche.
//
// Le serveur ne connaît pas les parcours : l'état d'une étape se DÉDUIT de ses
// quêtes — au journal, achevées —, de ce que le joueur a marqué lui-même, et de
// ce que ses étapes suivantes prouvent.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "quest/quest_catalog.h"

namespace moonclient {

// UN ARRÊT DU GUIDE d'une étape : à partir de cette valeur de sa variable, et
// jusqu'à l'arrêt suivant, les PNJ qui la font avancer. Aucun : les scripts du
// serveur n'en nomment pas à ce point.
struct QuestGuideStop {
  std::int32_t from_value = 0;
  std::vector<QuestNpc> npcs;
};

struct QuestChainStep {
  // La clé de l'étape dans son parcours ; celle de `after` et des marques.
  std::string key;
  std::string title;
  // L'épisode qui l'a apportée, « 13.1 » ; vide : non dit.
  std::string episode;
  // Ce qu'on y fait, en une ou deux lignes, balisage du jeu compris.
  std::string hint;
  std::optional<QuestNpc> npc;
  // LES PNJ À VOIR SELON L'AVANCÉE, par valeur croissante de `variable`. Le
  // guide ne sert qu'à une étape en cours.
  std::vector<QuestGuideStop> guide;
  // LES QUÊTES DE L'ÉTAPE : l'une au journal, et l'étape est en cours.
  std::vector<std::uint32_t> quests;
  // L'une d'elles achevée, et l'étape l'est. Vide : celles de `quests`.
  std::vector<std::uint32_t> finished_by;
  // LA VARIABLE DE PERSONNAGE qui garde son avancée sur le serveur, et la valeur
  // à partir de laquelle elle est achevée ; au-dessus de zéro, elle est en
  // cours. Quand le serveur l'a dite, elle prime sur les quêtes : bien des
  // étapes effacent les leurs en finissant. Vide : aucune.
  std::string variable;
  std::int32_t done_at = 0;
  // LA VALEUR À PARTIR DE LAQUELLE ELLE EST COMMENCÉE. En dessous, la variable
  // ne dit rien et l'étape se juge sur ses quêtes : un script peut la poser
  // avant d'en vérifier les prérequis.
  std::int32_t started_at = 1;
  // LES VALEURS AU-DESSUS DE `done_at` OÙ ELLE EST ENCORE EN COURS : un script
  // numérote parfois ses embranchements hors de la suite — 61, 71, 101… —
  // avant de revenir finir sous `done_at`.
  std::vector<std::int32_t> detours;
  // Les étapes qu'elle attend, par clé, et combien d'entre elles suffisent.
  // Zéro : toutes.
  std::vector<std::string> after;
  std::size_t needs = 0;
  // Les étapes qu'il suffit d'avoir COMMENCÉES pour l'ouvrir.
  std::vector<std::string> after_started;
  // Le niveau de base qu'elle demande ; zéro : aucun.
  int base_level = 0;
  // UNE ÉTAPE ANNEXE : le jeu ne la demande pas pour continuer l'histoire. Elle
  // ne compte pas dans l'avancée, et ne se propose qu'après les autres.
  bool side = false;
  // L'AFFICHE QUI LA PORTE, quand ce parcours l'emprunte à une autre parce
  // qu'une de ses étapes l'attend ; zéro : elle est de ce parcours. Une étape
  // empruntée n'est sur aucune ligne et ne compte ni dans l'avancée ni dans les
  // suggestions : elle ne sert qu'à juger ce qui l'attend.
  std::uint32_t home_entry_id = 0;
};

struct QuestChainLine {
  std::string key;
  std::string title;
  // La couleur de la ligne, 0xRRGGBB.
  std::uint32_t color_rgb = 0;
  // Les arrêts dans l'ordre, chacun ses étapes, par rang dans `QuestChain::steps`.
  std::vector<std::vector<std::size_t>> stops;
};

struct QuestChain {
  std::string title;
  std::vector<QuestChainLine> lines;
  // Dans l'ordre du fichier : celui des suggestions, à état égal. Les étapes
  // empruntées viennent après celles du parcours.
  std::vector<QuestChainStep> steps;

  // Le rang de l'étape de cette clé ; rien si le parcours ne la connaît pas.
  [[nodiscard]] std::optional<std::size_t> RankOf(std::string_view key) const;
  // La ligne qui porte cette étape ; rien si aucune.
  [[nodiscard]] std::optional<std::size_t> LineOf(std::size_t step_rank) const;
};

// ── L'ÉTAT D'UN PERSONNAGE ──────────────────────────────────────────────────

enum class QuestStepState : std::uint8_t {
  kDone,
  kInProgress,
  // Tout ce qu'elle demande est fait : on peut la commencer.
  kOpen,
  kLocked,
};

// D'OÙ L'ON SAIT qu'une étape est achevée.
enum class QuestStepProof : std::uint8_t {
  kNone,
  // Le serveur la dit achevée — sa quête ou sa variable —, ou le client a vu sa
  // quête sortir du journal achevée.
  kQuest,
  // Le joueur l'a marquée lui-même.
  kMarked,
  // Une étape qui la suit est en cours ou achevée : elle l'a forcément été.
  kInferred,
};

// CE QUE L'ON SAIT DU PERSONNAGE.
struct QuestChainFacts {
  // Les quêtes au journal, sans celles d'attente.
  std::span<const std::uint32_t> active_quests;
  // LES QUÊTES D'ATTENTE au journal (`cooldown` au catalogue) : le délai d'une
  // instance répétable court, donc elle a été faite. Elles ne mettent aucune
  // étape en cours ; une étape qui n'a qu'elles au journal est achevée.
  std::span<const std::uint32_t> waiting_quests;
  // Les quêtes achevées : dites par le serveur, ou vues sortir du journal.
  std::span<const std::uint32_t> finished_quests;
  // Les étapes que le joueur a marquées achevées, par clé.
  std::span<const std::string> marked_steps;
  // Les variables d'épisode que le serveur a dites ; une variable absente n'est
  // pas connue, et l'étape se juge alors sur ses quêtes.
  std::span<const std::pair<std::string, std::int32_t>> variables;
  // Zéro : inconnu, et aucun niveau ne ferme une étape.
  int base_level = 0;
};

struct QuestStepStatus {
  QuestStepState state = QuestStepState::kLocked;
  QuestStepProof proof = QuestStepProof::kNone;
  // Combien de ses étapes demandées sont achevées, et combien il en faut.
  std::size_t after_done = 0;
  std::size_t after_needed = 0;
  // Combien de ses étapes à commencer le sont (en cours ou achevées), sur
  // combien.
  std::size_t started_done = 0;
  std::size_t started_needed = 0;
  // Son niveau de base n'est pas atteint.
  bool level_short = false;
};

// L'ÉTAT DE CHAQUE ÉTAPE, au rang de `chain.steps`.
[[nodiscard]] std::vector<QuestStepStatus> QuestChainStatus(const QuestChain& chain,
                                                            const QuestChainFacts& facts);

// LA QUÊTE OÙ L'ON EN EST dans une étape : celle du journal, sinon celle qui
// suit sa dernière quête achevée, sinon sa première ; zéro : elle n'en a pas.
[[nodiscard]] std::uint32_t CurrentQuestOfStep(const QuestChainStep& step,
                                               const QuestChainFacts& facts);

// LA VALEUR DE SA VARIABLE que le serveur a dite ; rien : pas de variable, ou
// pas encore dite.
[[nodiscard]] std::optional<std::int32_t> QuestStepVariable(const QuestChainStep& step,
                                                            const QuestChainFacts& facts);

// L'ARRÊT DE SON GUIDE pour cette valeur ; nullptr : valeur inconnue, ou sous
// le premier arrêt — l'étape montre alors son PNJ de départ.
[[nodiscard]] const QuestGuideStop* GuideStopOf(const QuestChainStep& step,
                                                const QuestChainFacts& facts);

// LES VARIABLES D'ÉPISODE que ce parcours lit, chacune une fois, ajoutées à
// `into` si elles n'y sont pas déjà.
void CollectQuestChainVariables(const QuestChain& chain, std::vector<std::string>& into);

// LES ÉTAPES À PROPOSER, la meilleure d'abord : celles en cours, puis celles
// qu'on peut commencer, chaque groupe dans l'ordre du fichier ; les annexes
// après toutes les autres, dans le même ordre.
[[nodiscard]] std::vector<std::size_t> QuestChainSuggestions(
    const QuestChain& chain, std::span<const QuestStepStatus> status);

}  // namespace moonclient
