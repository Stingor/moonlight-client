#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/connection.h"
#include "ro/net/survivors_ranking.h"
#include "ro/net/ui_caps.h"
#include "ro/net/world_update.h"
#include "ro/proto/packet_lengths.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_journal.h"
#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_score.h"
#include "ro/sim/survivors_terrain.h"
#include "ro/sim/survivors_week.h"

#include "game/surface_announcer.h"
#include "game/survivors_book_mode.h"
#include "game/survivors_ranking_mode.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/survivors_fixture.h"
#include "support/survivors_ranking_server.h"
#include "support/temp_directory.h"
#include "survivors/arena_choice.h"
#include "survivors/survivors_book.h"
#include "survivors/survivors_file.h"
#include "survivors/survivors_pending.h"
#include "survivors/survivors_save.h"
#include "survivors/survivors_stage.h"

// LE BANC DU CLASSEMENT EN JEU, partagé par ses essais.
namespace ranking_bench {

namespace rn = ro::net;
namespace sim = ro::sim;
namespace ts = ro::test_support;
using moonclient::SurvivorsBoardKind;
using moonclient::SurvivorsBookMode;
using moonclient::SurvivorsRankingFacts;
using moonclient::SurvivorsRankingMode;
using moonclient::SurvivorsRankingNow;
using moonclient::SurvivorsRunRanking;
using moonclient::SurvivorsScreen;
using moonclient::SurvivorsStage;

constexpr const char* kServerKey = "127.0.0.1:6900";
constexpr std::uint32_t kAlice = 150001;
constexpr std::uint32_t kAccount = 2000001;
constexpr std::uint64_t kLocalSeed = 77;
constexpr std::int64_t kMsPerSecond = 1000;
constexpr std::int32_t kArenaSideCells = 64;
// Une partie minuscule dure une minute ; l'arrivée, le voile et le bandeau en
// ajoutent quelques secondes.
constexpr int kMostFrames = 20000;
// Le mercredi 21 octobre 2026, à midi UTC : loin d'un changement de semaine.
constexpr sim::CivilDate kBenchDay{.year = 2026, .month = 10, .day = 21};
constexpr std::int64_t kBenchHour = 12;
// La longueur qu'une table d'essai donne à toute trame qu'elle connaît.
constexpr std::int16_t kKnownLength = 25;

[[nodiscard]] inline std::int64_t BenchStartUtcS() {
  return sim::DayOfCivilDate(kBenchDay) * sim::kSecondsPerDay + kBenchHour * sim::kSecondsPerHour;
}

// Une table des longueurs qui connaît tout, ou tout sauf `missing`.
[[nodiscard]] inline moonclient::PacketLengthOf TableWithout(std::optional<std::uint16_t> missing) {
  return [missing](std::uint16_t opcode) -> std::optional<std::int16_t> {
    if (missing == opcode) return std::nullopt;
    return kKnownLength;
  };
}

// Une partie classée émet la demande de son jeton, puis à sa fin un morceau de
// journal (celui d'une partie minuscule tient en un seul) et son `END`.
constexpr std::size_t kBeginFrames = 1;
constexpr std::size_t kEndFrames = 2;

[[nodiscard]] inline std::uint16_t OpcodeOf(std::span<const std::uint8_t> bytes) {
  constexpr unsigned kBitsPerByte = 8;
  return static_cast<std::uint16_t>(bytes[0] | (bytes[1] << kBitsPerByte));
}

[[nodiscard]] inline rn::Frame FrameOf(std::vector<std::uint8_t> bytes) {
  const std::uint16_t opcode = OpcodeOf(bytes);
  return rn::Frame{.opcode = opcode, .bytes = std::move(bytes)};
}

// LE BANC : le classement, une liaison en boucle locale dont chaque trame
// émise est relevée, le serveur simulé et le carnet, sur une même horloge.
struct Bench {
  explicit Bench(ts::SurvivorsRankingServerSetup setup)
      : server(std::move(setup)),
        mode(sim::kSurvivorsRulesetVersion, TableWithout(std::nullopt)),
        book([this] { return utc_s(); }),
        link(ro::test::Connect(loopback)) {
    server.AddCharacter(kAlice, kAccount, "Alice");
    link.set_send_observer([this](std::span<const std::uint8_t> frame) {
      sent.emplace_back(frame.begin(), frame.end());
    });
    stage.Open();
    Pump();
  }

  [[nodiscard]] std::int64_t utc_s() const { return BenchStartUtcS() + elapsed_ms / kMsPerSecond; }

  // Une image : l'horloge avance, le classement suit, ce qu'il émet arrive au
  // serveur, et les réponses reviennent par le flux.
  void Pump(std::int64_t ms = 0) { Deliver(PumpHeld(ms)); }

  // Une image dont les réponses du serveur sont gardées au lieu d'arriver.
  [[nodiscard]] ts::SurvivorsRankingServer::Frames PumpHeld(std::int64_t ms, bool verified = true,
                                                            std::uint32_t map_entries = 1) {
    elapsed_ms += ms;
    server.SetNowMs(BenchStartUtcS() * kMsPerSecond + elapsed_ms);
    const std::size_t before = sent.size();
    mode.Pump(link,
              SurvivorsRankingFacts{
                  .verified = verified,
                  .map_entries = map_entries,
                  .server_key = kServerKey,
                  .character_id = kAlice,
                  .character_name = "Alice",
                  .now = SurvivorsRankingNow{.steady_ms = elapsed_ms, .utc_s = utc_s()}},
              root.path());
    return RepliesFrom(before);
  }

  // Ce que le serveur répond aux trames émises depuis celle de rang `first`.
  [[nodiscard]] ts::SurvivorsRankingServer::Frames RepliesFrom(std::size_t first) {
    ts::SurvivorsRankingServer::Frames replies;
    for (std::size_t index = first; index < sent.size(); ++index) {
      for (std::vector<std::uint8_t>& reply : server.Receive(kAlice, sent[index])) {
        replies.push_back(std::move(reply));
      }
    }
    return replies;
  }

  // Les trames reçues à l'instant courant, avant l'image qui les suit.
  void Deliver(const ts::SurvivorsRankingServer::Frames& frames) {
    for (const std::vector<std::uint8_t>& frame : frames) {
      CHECK(mode.ApplyFrame(FrameOf(frame), elapsed_ms) == rn::FrameOutcome::kApplied);
    }
  }

  // Le départ de l'accueil, commencé sur l'étage.
  void Launch(SurvivorsBoardKind kind) {
    book.Choose(kind);
    const std::optional<SurvivorsBookMode::Begun> begun =
        mode.Launch(book, ts::TinyRules(), root.path(), kLocalSeed);
    REQUIRE(begun.has_value());
    Begin(*begun);
  }

  void Begin(const SurvivorsBookMode::Begun& begun) {
    REQUIRE(stage.Begin(ts::TinyRules(), ts::PillarArena(kArenaSideCells), begun.start, begun.board)
                .has_value());
  }

  // La partie jouée jusqu'à son bilan, chaque offre prise à la première carte,
  // puis rapportée comme le mode la rapporte ; le carnet la crédite.
  void PlayToSummary() {
    stage.Loaded();
    for (int frames = 0; stage.entered() != SurvivorsScreen::kSummary; ++frames) {
      REQUIRE(frames < kMostFrames);
      moonclient::SurvivorsIntent intent{.proceed = true};
      if (stage.screen() == SurvivorsScreen::kChoosing) {
        intent.answer = sim::SurvivorsAnswer{.kind = sim::AnswerKind::kPick, .offer_index = 0};
      }
      stage.Advance(sim::kSurvivorsStepMs, intent);
      elapsed_ms += sim::kSurvivorsStepMs;
    }
    mode.FollowEnded(stage, false);
    book.FollowEntered(stage, ts::TinyRules(), root.path());
  }

  [[nodiscard]] moonclient::SurvivorsSave Save() const {
    return moonclient::SurvivorsSaveFile().Load(root.path()).save;
  }

  ts::SurvivorsRankingServer server;
  SurvivorsRankingMode mode;
  SurvivorsBookMode book;
  SurvivorsStage stage;
  const ts::TempDirectory root;
  ro::test::LoopbackServer loopback;
  rn::Connection link;
  std::vector<std::vector<std::uint8_t>> sent;
  std::int64_t elapsed_ms = 0;
};

}  // namespace ranking_bench
