#pragma once

// CE QUE L'AVANCÉE CHANGE AU SUIVI DES ÉTAPES RECOMMANDÉES. D'un relevé de
// l'état d'un parcours au suivant : les étapes que le journal cesse de montrer
// alors qu'elles sont en cours, celles qui avancent, celles qui s'achèvent — et
// l'étape qui prend la suite d'une étape achevée. Voir `quest_chain.h`.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "quest/quest_chain.h"

namespace moonclient {

// L'ÉTAT D'UNE ÉTAPE À UN INSTANT, et où l'on en est dedans.
struct QuestStepMark {
  QuestStepState state = QuestStepState::kLocked;
  QuestStepProof proof = QuestStepProof::kNone;
  // La valeur de sa variable, quand le serveur l'a dite ; et la quête où l'on en
  // est. L'une ou l'autre qui change, et l'étape a avancé.
  std::optional<std::int32_t> value;
  std::uint32_t current_quest = 0;
  // Une de ses quêtes est au journal : le journal la montre déjà.
  bool in_journal = false;

  [[nodiscard]] bool operator==(const QuestStepMark&) const = default;
};

// LE RELEVÉ D'UN PARCOURS pour ces faits, au rang de `chain.steps`.
[[nodiscard]] std::vector<QuestStepMark> MarkQuestChain(const QuestChain& chain,
                                                        const QuestChainFacts& facts);

// CE QUI A CHANGÉ entre deux relevés, par rang d'étape. Les étapes empruntées à
// une autre affiche n'y sont jamais : leur affiche les relève.
struct QuestJourneyNews {
  // EN COURS SANS QUÊTE AU JOURNAL, ce qui n'était pas le cas : elle vient de
  // commencer ainsi, ou le serveur vient d'effacer sa quête. Le journal ne la
  // montre pas.
  std::vector<std::size_t> unseen;
  // EN COURS AVANT COMME APRÈS, à un autre point.
  std::vector<std::size_t> advanced;
  // ACHEVÉE, et elle ne l'était pas.
  std::vector<std::size_t> finished;
};

// Deux relevés qui ne sont pas de ce parcours — tailles différentes — ne disent
// rien.
[[nodiscard]] QuestJourneyNews CompareQuestChainMarks(const QuestChain& chain,
                                                      std::span<const QuestStepMark> before,
                                                      std::span<const QuestStepMark> after);

// LES QUÊTES QU'UN RELEVÉ SAIT ACHEVÉES : toutes celles d'une étape achevée,
// ajoutées à `into` sans ordre. Le serveur efface bien des quêtes d'une étape
// en la finissant : seule l'étape les sait faites. ⚠ PAS CELLES D'UNE ÉTAPE QUE
// LE JOUEUR A MARQUÉE LUI-MÊME : sa marque ne vaut que pour le parcours. Ni
// celles d'une étape empruntée : son affiche les relève.
void CollectQuestsOfDoneSteps(const QuestChain& chain, std::span<const QuestStepMark> marks,
                              std::vector<std::uint32_t>& into);

// L'ÉTAPE QUI PREND LA SUITE d'une étape achevée : sur sa ligne, la première
// qui reste à faire à son arrêt ou aux suivants ; à défaut, une étape d'une
// autre ligne qui l'attendait. Parmi plusieurs : en cours avant disponible,
// l'histoire avant les annexes, puis l'ordre du fichier. Rien : la ligne est
// finie, ou sa suite attend encore autre chose.
[[nodiscard]] std::optional<std::size_t> NextStepAfter(const QuestChain& chain,
                                                       std::span<const QuestStepMark> marks,
                                                       std::size_t finished_rank);

}  // namespace moonclient
