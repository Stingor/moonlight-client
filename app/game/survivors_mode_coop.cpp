#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "ro/core/i18n.h"
#include "ro/core/log.h"
#include "ro/net/action.h"
#include "ro/sim/survivors_match.h"
#include "ro/sim/survivors_meta.h"

#include "game/survivors_coop_mode.h"
#include "game/survivors_mode.h"
#include "survivors/arena_choice.h"
#include "survivors/survivors_book.h"
#include "survivors/survivors_looks.h"
#include "voice/voice_mode.h"
#include "world/actor_view.h"

// LA COOP DANS LE MODE : le salon du groupe depuis l'accueil, le départ que le
// serveur donne, et ce que chaque image de partie doit au transport.

namespace moonclient {
namespace {

using ro::net::SurvivorsCoopAction;
using ro::net::SurvivorsCoopState;

// Le visage d'un personnage sans acteur : le même que seul.
constexpr std::uint8_t kFallbackFaceSex = 1;
constexpr std::uint16_t kFallbackFaceHair = 1;
// L'attente des autres se dit après ceci. Le serveur sort de la partie un joueur figé
// bien avant cela : renoncer ne sert que s'il ne le fait pas, ou s'il est perdu.
constexpr std::uint64_t kCoopWaitNoticeMs = 3000;
constexpr std::uint64_t kCoopGiveUpMs = 90000;
// « Votre groupe est déjà en partie » se dit ce temps : le serveur ne dit pas à qui est
// resté dehors que la partie s'est finie, et un nouveau clic le lui apprendrait.
constexpr std::uint64_t kCoopPlayingNoticeMs = 8000;
// Un choix que le serveur n'a pas encore montré se redit après ceci : sa cadence peut
// l'avoir refusé.
constexpr std::uint64_t kCoopChoiceRetryMs = 500;
// Une alerte du monde réel reste dite tout ce temps.
constexpr std::uint64_t kCoopAlertNoticeMs = 6000;

[[nodiscard]] bool Sitting(const ro::sim::World& world) {
  const ro::sim::Actor* player = world.player();
  return player != nullptr && player->posture == ro::sim::Posture::kSitting;
}

}  // namespace

void SurvivorsMode::FollowCoopDoor(SurvivorsStage& stage, const SurvivorsContext& context,
                                   const ro::ui::SurvivorsPrepareAsk& asked, bool refused) {
  if (context.coop == nullptr) return;
  SurvivorsCoopMode& coop = *context.coop;
  MinigameWindows& windows = *context.minigames;
  const ro::net::SurvivorsCoopLobby& lobby = coop.lobby();
  const bool in_lobby = lobby.state == SurvivorsCoopState::kLobby;
  if (lobby.state != SurvivorsCoopState::kPlaying) {
    coop_playing_seen_ms_ = 0;
  } else if (coop_playing_seen_ms_ == 0) {
    coop_playing_seen_ms_ = context.now_ms;
  } else if (context.now_ms - coop_playing_seen_ms_ >= kCoopPlayingNoticeMs) {
    coop.ForgetLobby();
    coop_playing_seen_ms_ = 0;
  }

  if (asked.coop_enter) coop.Ask(*context.link, SurvivorsCoopAction::kEnter);
  if (asked.coop_leave) {
    coop.Ask(*context.link, SurvivorsCoopAction::kLeave);
  }
  // LE CHOIX DE CE JOUEUR, que les autres lisent au salon. Il part avant « prêt », qui le
  // suit donc sur le fil : le serveur annule « prêt » quand le choix change.
  const ro::sim::ClassRule* chosen_class = PlayingClass();
  if (chosen_class != nullptr) {
    // Une partie part de l'auto-attaque seule : le choix ne porte plus de skill.
    constexpr std::uint16_t kNoFirstSkill = 0;
    if (coop.ChoiceOwed(context.own_char_id, chosen_class->class_id, kNoFirstSkill) &&
        (asked.coop_ready || coop_choice_sent_ms_ == 0 ||
         context.now_ms - coop_choice_sent_ms_ >= kCoopChoiceRetryMs)) {
      coop.Ask(*context.link, SurvivorsCoopAction::kChoice,
               ro::net::SurvivorsCoopChoicePart(chosen_class->class_id, kNoFirstSkill));
      coop_choice_sent_ms_ = context.now_ms;
    }
  }
  if (asked.coop_ready && !refused) {
    // LA PART DE CE JOUEUR : la partie libre que l'accueil a réglée, et son apparence.
    const SurvivorsBookMode::Begun begun =
        book_.StartAs(SurvivorsBoardKind::kFree, Rules(), context.client_root, 0);
    const ro::sim::ClassRule* hero_class = ro::sim::FindClass(Rules(), begun.start.class_id);
    if (hero_class != nullptr) {
      ro::sim::SurvivorsCoopPart part;
      part.ruleset_version = Rules().ruleset_version;
      part.rules_digest = ro::sim::SurvivorsRulesDigest(Rules());
      part.arena_id = begun.start.arena_id;
      part.cursed_water = begun.start.cursed_water;
      part.grounds = ArenaGroundsOf(context.vfs, Rules());
      part.player.class_id = begun.start.class_id;
      part.player.first_skill_id = begun.start.first_skill_id;
      part.player.loadout = begun.start.loadout;
      part.player.lives = begun.start.lives;
      part.player.leaves =
          ro::sim::LoadoutOf(ro::sim::ShippedSurvivorsMeta(), desk_.save().meta.ranks, *hero_class)
              .leaves;
      part.player.locked_ids = begun.start.locked_ids;
      std::vector<std::uint8_t> bytes = ro::sim::EncodeSurvivorsCoopPart(part);
      const ro::sim::Actor* player = context.world->player();
      const ro::render::ActorLook face =
          player != nullptr
              ? LookOf(*player)
              : ro::render::ActorLook{
                    .player = true, .sex = kFallbackFaceSex, .hair = kFallbackFaceHair};
      const std::vector<std::uint8_t> look = EncodeCoopLook(face);
      bytes.insert(bytes.end(), look.begin(), look.end());
      coop.Ask(*context.link, SurvivorsCoopAction::kReady, bytes);
    }
  }

  // CE JOUEUR EST PRÊT QUAND LE SERVEUR LE DIT : un paquet refusé par sa cadence ne
  // laisse pas croire le contraire.
  bool own_ready = false;
  coop_members_.clear();
  for (const ro::net::SurvivorsCoopMember& member : lobby.members) {
    own_ready = own_ready || (member.char_id == context.own_char_id && member.ready);
    // Un choix que les règles de ce client ne connaissent pas ne se nomme pas.
    const ro::sim::ClassRule* member_class = ro::sim::FindClass(Rules(), member.class_id);
    const bool skill_known = member_class != nullptr && member.first_skill_id != 0 &&
                             ro::sim::OpensRun(Rules(), member.first_skill_id);
    coop_members_.push_back(ro::ui::SurvivorsPrepareCoopMember{
        .name = member.name.c_str(),
        .ready = member.ready,
        .class_title = member_class != nullptr ? ClassTitleOf(*member_class) : nullptr,
        .skill_name = skill_known ? views_.StarterSkillName(member.first_skill_id, context.tables)
                                  : nullptr});
  }
  coop_refusals_.clear();
  const auto say_if = [&](std::uint32_t bit, const char* text) {
    if ((lobby.refusals & bit) != 0) coop_refusals_.push_back(text);
  };
  say_if(ro::net::kSurvivorsCoopTooMany,
         ro::core::TrText("Le groupe compte plus de quatre membres."));
  say_if(ro::net::kSurvivorsCoopTooFew,
         ro::core::TrText("Il faut au moins deux membres du groupe en ligne."));
  say_if(ro::net::kSurvivorsCoopOffline, ro::core::TrText("Un membre du groupe est hors ligne."));
  say_if(ro::net::kSurvivorsCoopOutOfTown,
         ro::core::TrText("Un membre du groupe n'est ni en ville ni en intérieur."));
  say_if(ro::net::kSurvivorsCoopNotInLobby,
         ro::core::TrText("Un membre du groupe n'est pas au salon."));
  say_if(ro::net::kSurvivorsCoopNoClient,
         ro::core::TrText("Un membre du groupe joue sur un client qui ne connaît pas la coop."));
  if (lobby.state == SurvivorsCoopState::kPlaying) {
    coop_refusals_.push_back(ro::core::TrText("Votre groupe est déjà en partie."));
  }
  windows.survivors_prepare_view.coop = ro::ui::SurvivorsPrepareCoop{.shown = coop.announced(),
                                                                     .in_lobby = in_lobby,
                                                                     .ready = own_ready,
                                                                     .members = coop_members_,
                                                                     .refusals = coop_refusals_};
  EnterCoop(stage, context);
}

void SurvivorsMode::EnterCoop(SurvivorsStage& stage, const SurvivorsContext& context) {
  if (context.coop == nullptr || stage.owns_screen()) return;
  SurvivorsCoopMode& coop = *context.coop;
  const std::optional<ro::net::SurvivorsCoopStart> started = coop.TakeStart();
  if (!started.has_value()) return;
  const std::optional<SurvivorsCoopDeparture> departure =
      DepartureOf(*started, context.own_char_id, Rules());
  const auto refuse = [&](const char* why, const char* said = ro::core::Tr(
                                               "La partie du groupe ne peut pas commencer.")) {
    context.say(said);
    ro::core::LogWarning("coop : {}", why);
    coop.Ask(*context.link, SurvivorsCoopAction::kLeave);
  };
  if (!departure.has_value()) {
    refuse("le départ se lit mal, ou les règles ou le sol des clients diffèrent",
           ro::core::Tr("Les clients du groupe n'ont pas la même version : la partie ne peut pas "
                        "commencer."));
    return;
  }
  // CE QUI INTERDIT D'ENTRER a pu survenir après « prêt » : une boutique, un dialogue, un
  // monstre. Un échange, lui, s'annule tout seul une fois en partie.
  if (const std::optional<EntryRefusal> entry = Judge(EntryFactsOf(*context.world, context.aside));
      entry.has_value() && *entry != EntryRefusal::kTradeOpen) {
    refuse(RefusalText(*entry),
           ro::core::Tr("Votre personnage est occupé : la partie du groupe part sans vous."));
    return;
  }
  const ro::sim::ArenaRule* arena = ro::sim::FindArena(Rules(), departure->start.arena_id);
  if (arena == nullptr || context.vfs == nullptr || context.wardrobe == nullptr) {
    refuse("arène inconnue, ou archives absentes");
    return;
  }
  auto walk = ArenaWalkOf(context.vfs, *arena);
  if (!walk) {
    refuse("le sol de l'arène ne se lit pas");
    return;
  }
  coop.Roster(*started, context.own_char_id);
  // Ce que le chemin rapide a gardé vient de la partie d'avant.
  if (context.voice != nullptr) (void)context.voice->TakeCoop();
  stage.Open();
  if (auto begun = stage.BeginCoop(Rules(), std::move(*walk), departure->start,
                                   departure->local_player, departure->input_delay_ticks);
      !begun) {
    ro::core::LogWarning("coop : {}", ro::core::Describe(begun.error()));
    refuse("la partie refuse de commencer");
    return;
  }
  local_hero_ = departure->local_player;
  ally_faces_ = departure->looks;
  ally_bodies_ = {};
  coop_left_told_ = false;
  coop_alert_until_ms_ = 0;
  if (!posture_.seated_by_us() && posture_.SitOnEntry(Sitting(*context.world)) &&
      context.link->is_open()) {
    if (auto sat = ro::net::RequestSit(*context.link, true); !sat) {
      ro::core::LogWarning("survivors : s'asseoir — {}", ro::core::Describe(sat.error()));
    }
  }
  AfterBegin(context);
}

void SurvivorsMode::FollowCoopFrame(SurvivorsStage& stage, const SurvivorsContext& context) {
  if (context.coop == nullptr || !stage.board().coop) return;
  SurvivorsCoopFastPath fast_path;
  if (context.voice != nullptr) {
    fast_path.take = [voice = context.voice] {
      std::vector<ro::net::SurvivorsCoopFrame> frames;
      for (ro::voice::CoopRelayed& relayed : voice->TakeCoop()) {
        frames.push_back(ro::net::SurvivorsCoopFrame{.char_id = relayed.sender_id,
                                                     .payload = std::move(relayed.payload)});
      }
      return frames;
    };
    fast_path.post = [voice = context.voice](std::vector<std::uint8_t> payload) {
      voice->PostCoop(std::move(payload));
    };
  }
  context.coop->Carry(stage, *context.link, fast_path);
  const bool excluded = context.coop->TakeExcluded();
  if (stage.coop() && !stage.coop_over() && !coop_left_told_) {
    // UNE DIVERGENCE N'EST LA FAUTE DE PERSONNE : la partie s'arrête ici, mais son bilan
    // et ce qu'elle a rapporté restent acquis.
    if (stage.match()->diverged()) {
      context.say(ro::core::Tr("La partie du groupe a divergé : elle s'arrête ici."));
      ro::core::LogWarning("coop : l'empreinte d'un autre client diffère de la nôtre");
      stage.AbandonCoop();
    } else if (excluded) {
      context.say(ro::core::Tr("Vous n'êtes plus dans la partie du groupe."));
      stage.AbandonCoop();
    } else if (stage.coop_stalled_ms() >= kCoopGiveUpMs) {
      context.say(ro::core::Tr("Le groupe ne répond plus : vous quittez la partie."));
      stage.AbandonCoop();
    }
  }
  // UN JOUEUR QUI ABANDONNE OU QUI A FINI quitte l'équipe tout de suite, sans attendre
  // de quitter son bilan : c'est ce qui rend le salon au groupe. Ses dernières entrées
  // viennent de partir.
  if ((!stage.coop() || stage.coop_over()) && !coop_left_told_) {
    context.coop->Ask(*context.link, SurvivorsCoopAction::kLeave);
    coop_left_told_ = true;
  }
}

const char* SurvivorsMode::TeamNotice(const SurvivorsStage& stage,
                                      std::uint64_t now_ms) const noexcept {
  if (meeting_.holding() && meeting_rule_ != nullptr) {
    return ro::core::TrText("Restez près de la cuve : le Croisé en brise la vitre…");
  }
  if (meeting_.TellingAt(stage.presentation_ms()) && meeting_rule_ != nullptr) {
    if (meeting_rule_->feat_key == kCrusaderMeetingFeat) {
      return ro::core::TrText("Le Croisé est sorti de sa cuve : sa classe est débloquée.");
    }
    if (meeting_rule_->feat_key == kMerchantMeetingFeat) {
      return ro::core::TrText("L'Alchemist a vu vos zeny : sa classe est débloquée.");
    }
    return meeting_rule_->feat_key == kArcherMeetingFeat
               ? ro::core::TrText("Le Hunter vous a rejoint : sa classe est débloquée.")
               : ro::core::TrText("L'Assassin vous a vu passer : sa classe est débloquée.");
  }
  if (!stage.coop() || stage.coop_over()) return nullptr;
  if (stage.coop_stalled_ms() >= kCoopWaitNoticeMs) {
    return ro::core::TrText("En attente des autres joueurs…");
  }
  if (banner_.has_value() && now_ms < coop_alert_until_ms_) return BannerText(*banner_);
  return nullptr;
}

void SurvivorsMode::NoteCoopAlert(std::uint64_t now_ms) {
  coop_alert_until_ms_ = now_ms + kCoopAlertNoticeMs;
}

void SurvivorsMode::PoseAllyLooks(const SurvivorsStage& stage) {
  if (!arena_.has_value() || stage.play() == nullptr) return;
  const ro::sim::SurvivorsField& field = stage.play()->run().field();
  for (std::size_t index = 0; index < ro::sim::HeroCount(field); ++index) {
    if (index == field.stage) continue;
    const ro::sim::ClassRule* hero_class = ro::sim::ClassAt(field, index);
    if (hero_class == nullptr) continue;
    const HeroBody body = HeroBodyOf(*hero_class, ro::sim::HeroAt(field, index));
    if (ally_bodies_[index] == body) continue;
    arena_->SetAllyLook(index, HeroLook(ally_faces_[index], *hero_class, body), *hero_class);
    ally_bodies_[index] = body;
  }
}

}  // namespace moonclient
