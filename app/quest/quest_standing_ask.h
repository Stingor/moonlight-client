#pragma once

// QUAND REDEMANDER L'AVANCÉE DES PARCOURS. Le serveur ne la pousse jamais : il
// répond à une demande. Or une étape recommandée se juge sur une variable
// d'épisode que bien des scripts font avancer SANS toucher au journal : elle se
// redemande donc aux moments où elle a pu bouger, et ce qui se montre se
// rafraîchit en plus de loin en loin, faute de signe.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "ro/ui/quest_window.h"

namespace moonclient {

// Une demande par seconde et demie au plus : le serveur ignore les autres, sans
// le dire.
inline constexpr std::uint32_t kStandingLeastGapMs = 1500;
// TANT QU'UNE AVANCÉE SE MONTRE, elle se redemande à ce rythme même sans signe :
// une variable avance aussi sans dialogue ni quête — un déclencheur au sol, un
// monstre abattu —, et une demande ignorée par le serveur ne laisse aucune trace.
inline constexpr std::uint32_t kStandingRefreshMs = 20000;

// CE QUE LE CLIENT A SOUS LA MAIN pour montrer une avancée.
struct StandingSources {
  bool atlas = false;
  bool recommended = false;
  // Le panneau de suivi montre une étape de parcours.
  bool tracked_journey = false;
};

// QUELQUE CHOSE À L'ÉCRAN SE JUGE SUR L'AVANCÉE : l'atlas, les étapes en cours,
// une étape suivie, et l'onglet des recommandées ENTIER — sa liste coche chaque
// affiche faite, choisie ou non.
[[nodiscard]] bool StandingShown(const ro::ui::QuestWindowState& window,
                                 const StandingSources& sources);

// CE QUE L'IMAGE SAIT.
struct StandingMoment {
  // Un parcours, l'atlas ou une étape suivie se montre.
  bool shown = false;
  // RIEN NE SE MONTRE, mais le suivi guette une étape qui commencerait hors du
  // journal : les signes suffisent alors, sans rythme.
  bool watched = false;
  // Le serveur a déjà dit l'avancée une fois : il sert la demande. ⚠ UN SERVEUR
  // QUI NE LA SERT PAS couperait la session en la recevant.
  bool served = false;
  // La révision du journal.
  std::uint64_t revision = 0;
  // Un dialogue de PNJ est ouvert.
  bool in_dialogue = false;
  // La carte courante ; vide tant qu'on ne la connaît pas.
  std::string_view map_name;
  std::uint32_t now_ms = 0;
};

class QuestStandingAsk {
 public:
  // Une partie neuve : rien n'a été demandé ni entendu.
  void Reset();
  // VRAI : la demande part à cette image. L'appelant l'envoie, puis dit
  // `NoteAsked` si elle est partie. À appeler à chaque image : c'est ici que se
  // voient un dialogue qui se ferme et une carte qui change.
  [[nodiscard]] bool Due(const StandingMoment& moment);
  void NoteAsked(const StandingMoment& moment);
  // La réponse est arrivée ; `revision` est celle du journal APRÈS elle, qu'elle
  // a montée : elle ne doit pas relancer la demande.
  void NoteHeard(std::uint64_t revision);

 private:
  std::optional<std::uint64_t> asked_revision_;
  std::uint64_t heard_revision_ = 0;
  std::uint32_t asked_ms_ = 0;
  bool was_shown_ = false;
  bool was_in_dialogue_ = false;
  std::string map_name_;
  // Une demande est due, que la cadence ou le serveur a retenue.
  bool wanted_ = false;
};

}  // namespace moonclient
