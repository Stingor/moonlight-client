// QUAND L'AVANCÉE DES PARCOURS SE REDEMANDE : à chaque moment où une variable
// d'épisode a pu bouger, sans dépasser la cadence que le serveur admet.

#include "quest/quest_standing_ask.h"

#include <cstdint>

#include <catch2/catch_test_macros.hpp>

using moonclient::kStandingLeastGapMs;
using moonclient::kStandingRefreshMs;
using moonclient::QuestStandingAsk;
using moonclient::StandingMoment;
using moonclient::StandingShown;
using ro::ui::QuestTab;

namespace {

constexpr std::uint32_t kStartMs = 100000;
constexpr std::uint64_t kRevision = 7;

// Une avancée montrée, que le serveur sert, sur une carte connue.
StandingMoment Shown(std::uint32_t now_ms) {
  return StandingMoment{.shown = true,
                        .served = true,
                        .revision = kRevision,
                        .map_name = "ecl_in01",
                        .now_ms = now_ms};
}

// La première demande, partie et entendue : le point de départ des autres cas.
QuestStandingAsk AskedAndHeard() {
  QuestStandingAsk ask;
  const StandingMoment first = Shown(kStartMs);
  REQUIRE(ask.Due(first));
  ask.NoteAsked(first);
  ask.NoteHeard(kRevision);
  return ask;
}

}  // namespace

TEST_CASE("avancée : se montrer la demande une fois, et pas avant que le serveur la serve",
          "[quest_standing]") {
  QuestStandingAsk ask;
  StandingMoment moment = Shown(kStartMs);
  moment.served = false;
  CHECK_FALSE(ask.Due(moment));
  // SERVIE : la demande retenue part.
  moment.served = true;
  CHECK(ask.Due(moment));
  ask.NoteAsked(moment);
  ask.NoteHeard(kRevision);
  CHECK_FALSE(ask.Due(Shown(kStartMs + kStandingLeastGapMs)));
}

TEST_CASE("avancée : hors de vue, rien ne se demande", "[quest_standing]") {
  QuestStandingAsk ask;
  StandingMoment hidden = Shown(kStartMs);
  hidden.shown = false;
  CHECK_FALSE(ask.Due(hidden));
  hidden.in_dialogue = true;
  CHECK_FALSE(ask.Due(hidden));
  hidden.in_dialogue = false;
  CHECK_FALSE(ask.Due(hidden));
}

TEST_CASE("avancée : guettée sans se montrer, seuls les signes la demandent", "[quest_standing]") {
  QuestStandingAsk ask;
  StandingMoment watched = Shown(kStartMs);
  watched.shown = false;
  watched.watched = true;
  // NI À L'ENTRÉE, NI AU JOURNAL QUI BOUGE, NI AU RYTHME.
  CHECK_FALSE(ask.Due(watched));
  watched.revision = kRevision + 1;
  watched.now_ms += kStandingRefreshMs;
  CHECK_FALSE(ask.Due(watched));
  // UN DIALOGUE QUI SE FERME.
  watched.in_dialogue = true;
  CHECK_FALSE(ask.Due(watched));
  watched.in_dialogue = false;
  REQUIRE(ask.Due(watched));
  ask.NoteAsked(watched);
  ask.NoteHeard(watched.revision + 1);
  watched.revision += 1;
  watched.now_ms += kStandingRefreshMs;
  CHECK_FALSE(ask.Due(watched));
  // UNE CARTE QUI CHANGE.
  watched.map_name = "ecl_tdun04";
  CHECK(ask.Due(watched));
}

TEST_CASE("avancée : un dialogue de PNJ qui se ferme la redemande", "[quest_standing]") {
  QuestStandingAsk ask = AskedAndHeard();
  StandingMoment talking = Shown(kStartMs + kStandingLeastGapMs);
  talking.in_dialogue = true;
  // OUVERT, il ne demande rien : la variable bouge pendant le dialogue.
  CHECK_FALSE(ask.Due(talking));
  CHECK(ask.Due(Shown(kStartMs + kStandingLeastGapMs + 1)));
}

TEST_CASE("avancée : la cadence retient la demande, elle ne la perd pas", "[quest_standing]") {
  QuestStandingAsk ask = AskedAndHeard();
  StandingMoment talking = Shown(kStartMs + 1);
  talking.in_dialogue = true;
  CHECK_FALSE(ask.Due(talking));
  // FERMÉ TROP TÔT après la demande précédente : retenue.
  CHECK_FALSE(ask.Due(Shown(kStartMs + 2)));
  CHECK_FALSE(ask.Due(Shown(kStartMs + kStandingLeastGapMs - 1)));
  CHECK(ask.Due(Shown(kStartMs + kStandingLeastGapMs)));
}

TEST_CASE("avancée : une carte qui change la redemande, pas la première carte vue",
          "[quest_standing]") {
  QuestStandingAsk ask = AskedAndHeard();
  StandingMoment elsewhere = Shown(kStartMs + kStandingLeastGapMs);
  elsewhere.map_name = "ecl_tdun04";
  CHECK(ask.Due(elsewhere));
  ask.NoteAsked(elsewhere);
  ask.NoteHeard(kRevision);
  elsewhere.now_ms += kStandingLeastGapMs;
  CHECK_FALSE(ask.Due(elsewhere));

  // UNE CARTE QUI SE FAIT CONNAÎTRE n'est pas un changement.
  QuestStandingAsk fresh;
  StandingMoment unknown = Shown(kStartMs);
  unknown.map_name = {};
  REQUIRE(fresh.Due(unknown));
  fresh.NoteAsked(unknown);
  fresh.NoteHeard(kRevision);
  CHECK_FALSE(fresh.Due(Shown(kStartMs + kStandingLeastGapMs)));
}

TEST_CASE("avancée : le journal qui bouge la redemande, sa propre réponse non",
          "[quest_standing]") {
  QuestStandingAsk ask = AskedAndHeard();
  StandingMoment moved = Shown(kStartMs + kStandingLeastGapMs);
  moved.revision = kRevision + 1;
  CHECK(ask.Due(moved));
  ask.NoteAsked(moved);
  // LA RÉPONSE MONTE LA RÉVISION : entendue, elle ne relance rien.
  ask.NoteHeard(kRevision + 2);
  moved.revision = kRevision + 2;
  moved.now_ms += kStandingLeastGapMs;
  CHECK_FALSE(ask.Due(moved));
}

TEST_CASE("avancée : sans aucun signe, elle se redemande de loin en loin", "[quest_standing]") {
  QuestStandingAsk ask = AskedAndHeard();
  CHECK_FALSE(ask.Due(Shown(kStartMs + kStandingRefreshMs - 1)));
  const StandingMoment later = Shown(kStartMs + kStandingRefreshMs);
  CHECK(ask.Due(later));
  ask.NoteAsked(later);
  CHECK_FALSE(ask.Due(Shown(kStartMs + kStandingRefreshMs + kStandingLeastGapMs)));
}

TEST_CASE("avancée : une demande qui n'est pas partie reste due", "[quest_standing]") {
  QuestStandingAsk ask;
  const StandingMoment first = Shown(kStartMs);
  CHECK(ask.Due(first));
  // PAS DE `NoteAsked` : le lien était fermé.
  CHECK(ask.Due(Shown(kStartMs + 1)));
}

TEST_CASE("avancée : une partie neuve redemande", "[quest_standing]") {
  QuestStandingAsk ask = AskedAndHeard();
  ask.Reset();
  CHECK(ask.Due(Shown(kStartMs + 1)));
}

TEST_CASE("avancée : la liste des recommandées la montre sans qu'une affiche soit choisie",
          "[quest_standing]") {
  ro::ui::QuestWindowState window;
  window.open = true;
  window.tab = QuestTab::kRecommended;
  window.selected_recommended = 0;
  CHECK(StandingShown(window, {.recommended = true}));
  CHECK_FALSE(StandingShown(window, {.atlas = true}));
  window.open = false;
  CHECK_FALSE(StandingShown(window, {.atlas = true, .recommended = true}));
}

TEST_CASE("avancée : chaque onglet la montre selon ce qu'il lit", "[quest_standing]") {
  ro::ui::QuestWindowState window;
  window.open = true;
  window.tab = QuestTab::kActive;
  CHECK(StandingShown(window, {.recommended = true}));
  window.tab = QuestTab::kAtlas;
  CHECK(StandingShown(window, {.atlas = true}));
  CHECK_FALSE(StandingShown(window, {.recommended = true}));
  window.tab = QuestTab::kHistory;
  CHECK_FALSE(StandingShown(window, {.atlas = true, .recommended = true}));
  // UNE ÉTAPE SUIVIE se montre fenêtre fermée.
  window.open = false;
  CHECK(StandingShown(window, {.recommended = true, .tracked_journey = true}));
}
