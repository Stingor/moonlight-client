#include "quest/quest_standing_ask.h"

namespace moonclient {

bool StandingShown(const ro::ui::QuestWindowState& window, const StandingSources& sources) {
  if (sources.recommended && sources.tracked_journey) {
    return true;
  }
  if (!window.open) {
    return false;
  }
  switch (window.tab) {
    case ro::ui::QuestTab::kAtlas:
      return sources.atlas;
    case ro::ui::QuestTab::kActive:
    case ro::ui::QuestTab::kRecommended:
      return sources.recommended;
    case ro::ui::QuestTab::kWaiting:
    case ro::ui::QuestTab::kSuspended:
    case ro::ui::QuestTab::kHistory:
      return false;
  }
  return false;
}

void QuestStandingAsk::Reset() { *this = QuestStandingAsk(); }

bool QuestStandingAsk::Due(const StandingMoment& moment) {
  // LES SIGNES qu'une variable a pu bouger : un dialogue de PNJ qui se ferme,
  // une carte qui change.
  const bool dialogue_closed = was_in_dialogue_ && !moment.in_dialogue;
  was_in_dialogue_ = moment.in_dialogue;
  const bool map_changed = !map_name_.empty() && map_name_ != moment.map_name;
  if (map_name_ != moment.map_name) {
    map_name_ = moment.map_name;
  }
  if (moment.shown && !was_shown_) {
    wanted_ = true;
  }
  was_shown_ = moment.shown;
  // Ni montrée ni guettée, rien n'est dû : se montrer redemandera.
  if ((dialogue_closed || map_changed) && (moment.shown || moment.watched)) {
    wanted_ = true;
  }
  if (!moment.served || (!moment.shown && !moment.watched)) {
    return false;
  }
  const bool asked = asked_revision_.has_value();
  const std::uint32_t since_asked_ms = moment.now_ms - asked_ms_;
  // CE QUI SE MONTRE suit aussi le journal, et se rafraîchit faute de signe.
  if (moment.shown) {
    if (moment.revision != heard_revision_ && (!asked || moment.revision != *asked_revision_)) {
      wanted_ = true;
    }
    if (asked && since_asked_ms >= kStandingRefreshMs) {
      wanted_ = true;
    }
  }
  return wanted_ && (!asked || since_asked_ms >= kStandingLeastGapMs);
}

void QuestStandingAsk::NoteAsked(const StandingMoment& moment) {
  asked_revision_ = moment.revision;
  asked_ms_ = moment.now_ms;
  wanted_ = false;
}

void QuestStandingAsk::NoteHeard(std::uint64_t revision) { heard_revision_ = revision; }

}  // namespace moonclient
