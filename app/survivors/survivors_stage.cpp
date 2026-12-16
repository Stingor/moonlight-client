#include "survivors/survivors_stage.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>

#include "ro/core/error.h"
#include "ro/sim/survivors_journal.h"

namespace moonclient {
namespace {

using ro::sim::SurvivorsOutcome;
using ro::sim::SurvivorsPhase;

[[nodiscard]] PauseCause CauseOf(const SurvivorsIntent& intent) noexcept {
  if (intent.world_alert) return PauseCause::kWorldAlert;
  if (intent.focus_lost) return PauseCause::kFocusLost;
  if (intent.typing && !intent.escape) return PauseCause::kTyping;
  return PauseCause::kPlayer;
}

[[nodiscard]] bool AsksPause(const SurvivorsIntent& intent) noexcept {
  return intent.escape || intent.focus_lost || intent.world_alert || intent.typing;
}

}  // namespace

SurvivorsEnding EndingOf(const ro::sim::SurvivorsField& field, const SurvivorsRunBoard& board) {
  return SurvivorsEnding{.class_id = field.start.class_id,
                         .tally = field.tally,
                         .recap = field.recap,
                         .cards = field.hero.cards,
                         .zeny = field.hero.zeny,
                         .own_evolved = field.hero.evolutions > 0,
                         .board = board,
                         .victory = field.night.open ? std::optional(SurvivorsVictory{
                                                           .tally = field.night.victory,
                                                           .recap = field.night.victory_recap,
                                                           .zeny = field.night.victory_zeny})
                                                     : std::nullopt};
}

SurvivorsEnding VictoryOf(const SurvivorsEnding& ending) {
  SurvivorsEnding won = ending;
  if (!ending.victory.has_value()) return won;
  won.tally = ending.victory->tally;
  won.recap = ending.victory->recap;
  won.zeny = ending.victory->zeny;
  won.victory.reset();
  return won;
}

std::uint16_t EndingJobOf(const ro::sim::ClassRule& hero_class, const SurvivorsEnding& ending) {
  const bool evolved = ending.board.coop ? ending.own_evolved : ending.tally.evolutions > 0;
  ro::sim::SurvivorsHero body;
  body.level = ending.tally.level;
  body.evolutions = evolved ? 1 : 0;
  body.cards = ending.cards;
  return ro::sim::HeroJobOf(hero_class, body);
}

void SurvivorsStage::Open() {
  if (screen_ == SurvivorsScreen::kClosed) Enter(SurvivorsScreen::kPreparing);
}

ro::core::Result<void> SurvivorsStage::Begin(const ro::sim::SurvivorsRules& rules,
                                             std::optional<ro::sim::WalkMap> arena,
                                             const ro::sim::SurvivorsStart& start,
                                             const SurvivorsRunBoard& board) {
  if (screen_ != SurvivorsScreen::kPreparing && screen_ != SurvivorsScreen::kLoading &&
      screen_ != SurvivorsScreen::kSummary) {
    return ro::core::Fail(ro::core::ErrorCode::kInvalidArgument,
                          "une partie ne commence que depuis la préparation, le chargement ou le "
                          "bilan");
  }
  auto run = arena.has_value() ? ro::sim::SurvivorsRun::Start(rules, std::move(*arena), start)
                               : ro::sim::SurvivorsRun::Start(rules, start);
  if (!run) return std::unexpected(run.error());
  play_.emplace(std::move(*run));
  match_.reset();
  board_ = board;
  ending_.reset();
  news_ = {};
  chests_.clear();
  presentation_.Reset();
  chest_list_shown_ = false;
  pause_cause_ = PauseCause::kPlayer;
  held_pause_.reset();
  arrival_ms_ = 0;
  sightings_ = {};
  NoteSightings(sightings_, play_->run().field(), news_, presentation_.presentation_ms());
  Enter(SurvivorsScreen::kLoading);
  return {};
}

void SurvivorsStage::Loaded() {
  if (screen_ == SurvivorsScreen::kLoading) Enter(SurvivorsScreen::kArriving);
}

void SurvivorsStage::Advance(std::uint32_t elapsed_ms, const SurvivorsIntent& intent) {
  entered_.reset();
  news_ = {};
  clock_ms_ += elapsed_ms;
  if (match_.has_value()) {
    switch (screen_) {
      case SurvivorsScreen::kArriving:
      case SurvivorsScreen::kPlaying:
      case SurvivorsScreen::kPaused:
      case SurvivorsScreen::kChoosing:
      case SurvivorsScreen::kChest:
      case SurvivorsScreen::kNightOffer:
        AdvanceCoop(elapsed_ms, intent);
        return;
      case SurvivorsScreen::kClosed:
      case SurvivorsScreen::kPreparing:
      case SurvivorsScreen::kLoading:
      case SurvivorsScreen::kDying:
      case SurvivorsScreen::kWon:
      case SurvivorsScreen::kSummary:
        break;
    }
  }
  switch (screen_) {
    case SurvivorsScreen::kClosed:
    case SurvivorsScreen::kPreparing:
    case SurvivorsScreen::kLoading:
    case SurvivorsScreen::kSummary:
      return;
    case SurvivorsScreen::kArriving:
      AdvanceArriving(elapsed_ms, intent);
      return;
    case SurvivorsScreen::kPlaying:
      AdvancePlaying(elapsed_ms, intent);
      return;
    case SurvivorsScreen::kPaused:
      AdvancePaused(intent);
      return;
    case SurvivorsScreen::kChoosing:
      AdvanceChoosing(intent);
      return;
    case SurvivorsScreen::kChest:
      AdvanceChest(intent);
      return;
    case SurvivorsScreen::kDying:
      AdvanceEnd(elapsed_ms, intent, kDeathVeilMs);
      return;
    case SurvivorsScreen::kWon:
      AdvanceEnd(elapsed_ms, intent, kVictoryBannerMs);
      return;
    case SurvivorsScreen::kNightOffer:
      AdvanceNightOffer(intent);
      return;
  }
}

bool SurvivorsStage::Freeze() {
  if (!play_) return false;
  // En coop, le bilan se lit de la partie confirmée, pas de ce que le présent prédit.
  if (match_.has_value()) play_->Show(match_->confirmed(), 0);
  if (screen_ == SurvivorsScreen::kDying || screen_ == SurvivorsScreen::kWon ||
      screen_ == SurvivorsScreen::kNightOffer) {
    Enter(SurvivorsScreen::kSummary);
    return true;
  }
  if (play_->run().field().phase == SurvivorsPhase::kOver) return false;
  play_->Abandon();
  TakeNews();
  ending_ = EndingOf(play_->run().field(), board_);
  Enter(SurvivorsScreen::kSummary);
  return true;
}

void SurvivorsStage::ShowEnding(SurvivorsEnding ending) {
  play_.reset();
  board_ = ending.board;
  ending_ = std::move(ending);
  Enter(SurvivorsScreen::kSummary);
}

void SurvivorsStage::Close() { *this = SurvivorsStage(); }

bool SurvivorsStage::owns_screen() const noexcept {
  return screen_ != SurvivorsScreen::kClosed && screen_ != SurvivorsScreen::kPreparing;
}

const ro::sim::SurvivorsPlay* SurvivorsStage::play() const noexcept {
  return play_ ? &*play_ : nullptr;
}

const SurvivorsEnding* SurvivorsStage::ending() const noexcept {
  return ending_ ? &*ending_ : nullptr;
}

void SurvivorsStage::Enter(SurvivorsScreen screen) {
  screen_ = screen;
  entered_ = screen;
  entered_at_ms_ = clock_ms_;
  guard_.Arm(clock_ms_);
}

void SurvivorsStage::AdvancePlaying(std::uint32_t elapsed_ms, const SurvivorsIntent& intent) {
  if (AsksPause(intent)) {
    PauseFor(CauseOf(intent));
    return;
  }
  play_->Advance(elapsed_ms, ro::sim::SurvivorsInput{.heading = intent.heading});
  TakeNews();
  presentation_.Follow(play_->run().field().step, play_->blend_per_mille());
  FollowRun();
}

void SurvivorsStage::AdvanceArriving(std::uint32_t elapsed_ms, const SurvivorsIntent& intent) {
  if (AsksPause(intent)) {
    PauseFor(CauseOf(intent));
    return;
  }
  arrival_ms_ = static_cast<std::uint32_t>(
      std::min<std::uint64_t>(std::uint64_t{arrival_ms_} + elapsed_ms, kArrivalMs));
  if (arrival_ms_ >= kArrivalMs) Enter(SurvivorsScreen::kPlaying);
}

void SurvivorsStage::AdvanceChoosing(const SurvivorsIntent& intent) {
  HoldPause(intent);
  if (!intent.answer || !guard_.Accepts(clock_ms_)) return;
  if (!play_->Answer(*intent.answer)) return;
  TakeNews();
  FollowRun();
}

void SurvivorsStage::AdvanceChest(const SurvivorsIntent& intent) {
  HoldPause(intent);
  const bool clicked = intent.proceed && guard_.Accepts(clock_ms_);
  if (!chest_list_shown_) {
    if (clicked || screen_elapsed_ms() >= kChestRouletteMs) {
      chest_list_shown_ = true;
      guard_.Arm(clock_ms_);
    }
    return;
  }
  if (!clicked) return;
  chests_.clear();
  chest_list_shown_ = false;
  FollowRun();
}

void SurvivorsStage::AdvancePaused(const SurvivorsIntent& intent) {
  if (intent.abandon) {
    play_->Abandon();
    TakeNews();
    FollowRun();
    return;
  }
  // Une alerte arrivée pendant la pause du joueur prend le bandeau.
  if (intent.world_alert) pause_cause_ = PauseCause::kWorldAlert;
  // LA PAUSE DE LA SAISIE se lève avec elle, sans garde : aucun clic n'y
  // risque de relancer la horde par mégarde.
  const bool typing_done = pause_cause_ == PauseCause::kTyping && !intent.typing;
  if (typing_done || ((intent.escape || intent.resume) && guard_.Accepts(clock_ms_))) {
    Enter(arrival_ms_ < kArrivalMs ? SurvivorsScreen::kArriving : SurvivorsScreen::kPlaying);
  }
}

void SurvivorsStage::HoldPause(const SurvivorsIntent& intent) {
  // L'alerte l'emporte sur la perte de focus : son bandeau dit davantage.
  if (intent.world_alert) {
    held_pause_ = PauseCause::kWorldAlert;
  } else if (intent.focus_lost && !held_pause_) {
    held_pause_ = PauseCause::kFocusLost;
  }
}

void SurvivorsStage::AdvanceEnd(std::uint32_t elapsed_ms, const SurvivorsIntent& intent,
                                std::uint32_t lasts_ms) {
  presentation_.RunOn(elapsed_ms);
  if (screen_elapsed_ms() >= lasts_ms || (intent.proceed && guard_.Accepts(clock_ms_))) {
    Enter(SurvivorsScreen::kSummary);
  }
}

void SurvivorsStage::AdvanceNightOffer(const SurvivorsIntent& intent) {
  HoldPause(intent);
  if (!intent.night.has_value() || !guard_.Accepts(clock_ms_)) return;
  if (*intent.night && play_->BeginNight()) {
    TakeNews();
    FollowRun();
    return;
  }
  Enter(SurvivorsScreen::kSummary);
}

void SurvivorsStage::PauseFor(PauseCause cause) {
  pause_cause_ = cause;
  Enter(SurvivorsScreen::kPaused);
}

void SurvivorsStage::FollowRun() {
  const ro::sim::SurvivorsField& field = play_->run().field();
  if (field.phase == SurvivorsPhase::kOver) {
    ending_ = EndingOf(field, board_);
    switch (field.tally.outcome) {
      case SurvivorsOutcome::kFell:
        Enter(SurvivorsScreen::kDying);
        return;
      case SurvivorsOutcome::kAbandoned:
        Enter(SurvivorsScreen::kSummary);
        return;
      case SurvivorsOutcome::kVictory:
        if (field.night.open) {
          // Quitter la Nuit, ou la tenir jusqu'à sa garde, n'est pas mourir.
          Enter(field.hero.hp > 0 ? SurvivorsScreen::kSummary : SurvivorsScreen::kDying);
          return;
        }
        if (field.rules->night.most_ms != 0) {
          Enter(SurvivorsScreen::kNightOffer);
          return;
        }
        Enter(SurvivorsScreen::kWon);
        return;
      case SurvivorsOutcome::kRunning:
      case SurvivorsOutcome::kSurvived:
        Enter(SurvivorsScreen::kWon);
        return;
    }
    return;
  }
  if (!chests_.empty()) {
    chest_list_shown_ = false;
    Enter(SurvivorsScreen::kChest);
    return;
  }
  // Chaque choix s'ouvre avec sa garde, une relance comprise : ses offres
  // sont neuves.
  if (field.phase == SurvivorsPhase::kChoosing) {
    Enter(SurvivorsScreen::kChoosing);
    return;
  }
  if (held_pause_) {
    const PauseCause cause = *held_pause_;
    held_pause_.reset();
    PauseFor(cause);
    return;
  }
  if (screen_ != SurvivorsScreen::kPlaying) Enter(SurvivorsScreen::kPlaying);
}

void SurvivorsStage::TakeNews() {
  news_ = play_->TakeNews();
  chests_.insert(chests_.end(), news_.chests.begin(), news_.chests.end());
  NoteSightings(sightings_, play_->run().field(), news_, presentation_.presentation_ms());
}

}  // namespace moonclient
