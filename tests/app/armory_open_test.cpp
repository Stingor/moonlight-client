// CE QUI OUVRE L'ARMURERIE, hors de sa touche : le bouton des réglages et
// `/armurerie`, qui passent tous deux par `ArmoryDesk::Open`, et la nouveauté
// de l'accueil, dont le bouton tape cette commande.
//
// 🔴 OUVRIR NE REFERME JAMAIS : une demande tapée ou cliquée qui fermerait la
// fenêtre se lirait comme une commande ratée. Et sans la règle du serveur, rien
// ne part et la conversation dit pourquoi.
//
// 🔴 UNE FENÊTRE OUVERTE N'EST PAS UNE ARMURERIE TENUE : refusée ou restée sans
// réponse, l'ouverture laisse une fenêtre qui le dit, grise ses gestes et se
// redemande. Et refermer rend le verrou tout de suite, que la fenêtre se soit
// dessinée ou non.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/i18n.h"
#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/world.h"

#include "chat/opening_commands.h"
#include "chat/slash_commands.h"
#include "items/armory_desk.h"
#include "items/armory_words.h"
#include "motd/motd_stage.h"
#include "motd/motd_table.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"
#include "support/temp_directory.h"

using moonclient::ArmoryDesk;
using moonclient::MotdNews;
using moonclient::MotdStage;
using moonclient::MotdTable;
using moonclient::MotdWindows;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryNamedCommandFrame;
using ro::test_support::ArmorySetListFrame;
using ro::test_support::ArmorySetSpec;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::test_support::TempDirectory;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryView;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint32_t kNowMs = 10'000;
// Assez court pour qu'un essai qui n'attend RIEN ne traîne pas.
constexpr int kSilenceMs = 150;
constexpr std::string_view kArmoryNewsId = "2026-12-05-armurerie";
constexpr std::string_view kNewsDay = "2026-12-05";
constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint16_t kMaxSets = 60;
// Une épée rangée : la liste la plus courte qui se voit.
constexpr std::uint32_t kSwordPieceNo = 101;
constexpr std::uint32_t kSword = 1116;
constexpr std::uint8_t kWeaponType = 5;
const std::vector<ArmoryEntrySpec> kOneSword = {{.piece_no = kSwordPieceNo,
                                                 .item_id = kSword,
                                                 .type = kWeaponType,
                                                 .location = ro::sim::kEquipWeapon}};

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

struct Bench {
  LoopbackServer server;
  ro::net::Connection link;
  ro::sim::World world;
  ArmoryWindowState state;
  ArmoryDesk desk;
  std::uint32_t now_ms = kNowMs;

  Bench() : link(ro::test::Connect(server)) {
    world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
    world.session().server_rules_received = true;
  }

  // Le numéro de la dernière ouverture reçue.
  std::uint32_t open_serial = 0;

  [[nodiscard]] std::vector<std::uint8_t> Command(int timeout_ms = 2000) {
    std::vector<std::uint8_t> bytes = server.Receive(ArmoryCommandFrame(0, 0).size(), timeout_ms);
    if (const std::uint32_t serial = ro::test_support::ArmoryOpenSerialOf(bytes); serial != 0) {
      open_serial = serial;
    }
    return ro::test_support::WithoutOpenSerial(std::move(bytes));
  }
  [[nodiscard]] bool Silent() { return Command(kSilenceMs).empty(); }
  [[nodiscard]] bool Asked(ArmoryCommand command) {
    return Command() == ArmoryCommandFrame(Wire(command), 0);
  }
  void Open() { desk.Open(state, link, world, now_ms); }
  void Toggle() { desk.Toggle(state, link, world, now_ms); }
  void Do(const ArmoryWindowAction& asked) { desk.Apply(asked, state, link, world, now_ms); }
  void Feed(std::vector<std::uint8_t> bytes) {
    // Ignorée, une trame comprise est une réponse que le client a choisi de taire.
    const ro::net::FrameOutcome outcome = desk.ApplyFrame(FrameOf(std::move(bytes)), now_ms);
    REQUIRE(
        (outcome == ro::net::FrameOutcome::kApplied || outcome == ro::net::FrameOutcome::kIgnored));
  }
  void Verdict(ArmoryResult result) {
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .result = Wire(result)}));
  }
  // Ce que le serveur répond à une ouverture qu'il accepte : la liste, puis
  // le verdict, qui renvoie `serial` ; nul : sans numéro.
  void ServeList(std::uint32_t serial = 0) {
    const auto total = static_cast<std::uint16_t>(kOneSword.size());
    Feed(ArmoryListStartFrame(total, kMaxPieces, {}));
    Feed(ArmoryListFrame(kOneSword));
    Feed(ArmoryListEndFrame(total));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .arg = serial, .count = total}));
  }
  const ArmoryView& Compose() {
    desk.Compose(moonclient::ArmoryTables{}, world);
    return desk.view();
  }
};

// LE FRANÇAIS REVIENT à la fin de l'essai, quoi qu'il arrive.
struct FrenchAfter {
  FrenchAfter() = default;
  FrenchAfter(const FrenchAfter&) = delete;
  FrenchAfter& operator=(const FrenchAfter&) = delete;
  ~FrenchAfter() { ro::core::UseFrench(); }
};

// Le fichier de l'accueil que le dépôt livre, à deux dossiers au-dessus de cet
// essai : CMake compile chaque source sous son chemin absolu.
[[nodiscard]] MotdTable ShippedMotd() {
  const std::filesystem::path repo = std::filesystem::path(__FILE__).parent_path() / ".." / "..";
  std::ifstream shipped(repo / "dist" / "data" / "yaml_files" / "motd.yml", std::ios::binary);
  REQUIRE(shipped.is_open());
  const std::string text((std::istreambuf_iterator<char>(shipped)),
                         std::istreambuf_iterator<char>());
  auto table = MotdTable::Parse(text);
  REQUIRE(table.has_value());
  return std::move(*table);
}

// Le rang de la nouveauté de l'armurerie dans la table, qui est aussi le sien
// dans la vue quand `/motd` montre tout.
[[nodiscard]] std::size_t ArmoryNewsRank(const MotdTable& table) {
  const auto found = std::ranges::find(table.news(), kArmoryNewsId, &MotdNews::id);
  REQUIRE(found != table.news().end());
  return static_cast<std::size_t>(found - table.news().begin());
}

}  // namespace

TEST_CASE("Ouvrir l'armurerie : sans la règle du serveur, rien ne part et le refus se dit",
          "[app][armory]") {
  Bench bench;
  bench.world.session().armory_protocol = 0;
  bench.Open();
  CHECK_FALSE(bench.state.open);
  CHECK(bench.Silent());
  REQUIRE_FALSE(bench.world.chat_lines().empty());
  CHECK(bench.world.chat_lines().back().text == "Ce serveur ne sert pas l'armurerie.");
}

TEST_CASE("Ouvrir l'armurerie : avant les règles du serveur, le refus dit d'attendre",
          "[app][armory]") {
  Bench bench;
  bench.world.session().armory_protocol = 0;
  bench.world.session().server_rules_received = false;
  bench.Open();
  CHECK_FALSE(bench.state.open);
  CHECK(bench.Silent());
  REQUIRE_FALSE(bench.world.chat_lines().empty());
  CHECK(bench.world.chat_lines().back().text ==
        "Les règles du serveur ne sont pas encore arrivées : réessayez dans un instant.");
  // Les règles arrivent, avec l'armurerie : elle s'ouvre.
  bench.world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
  bench.world.session().server_rules_received = true;
  bench.Open();
  CHECK(bench.state.open);
}

TEST_CASE("Ouvrir l'armurerie : elle se prend au serveur, et une seconde demande ne referme pas",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  CHECK(bench.state.open);
  CHECK(bench.state.raise);
  CHECK(bench.Command() == ArmoryCommandFrame(static_cast<std::uint8_t>(ArmoryCommand::kOpen), 0));
  // Déjà ouverte : elle passe devant, sans un second octet.
  bench.state.raise = false;
  bench.Open();
  CHECK(bench.state.open);
  CHECK(bench.state.raise);
  CHECK(bench.Silent());
  // La touche, elle, bascule : c'est ce qui les distingue.
  bench.desk.Toggle(bench.state, bench.link, bench.world, kNowMs);
  CHECK_FALSE(bench.state.open);
}

TEST_CASE("/armurerie se lit sous ses trois noms, à la casse près, et se propose",
          "[app][armory]") {
  for (const std::string_view line : {"/armurerie", "/ARMURERIE", "/armory", "/Armeria"}) {
    INFO(line);
    CHECK(moonclient::IsArmoryCommand(line));
  }
  CHECK_FALSE(moonclient::IsArmoryCommand("/armurerie2"));
  CHECK_FALSE(moonclient::IsArmoryCommand("armurerie"));
  bool offered = false;
  for (const moonclient::SlashCommand& command : moonclient::SlashCommands()) {
    if (command.name == "armurerie") {
      offered = true;
      CHECK(command.aliases == "armory armeria");
      CHECK_FALSE(command.takes_argument);
      CHECK_FALSE(command.staff);
    }
  }
  CHECK(offered);
}

TEST_CASE("La nouveauté de l'armurerie a un bouton qui tape /armurerie", "[app][armory]") {
  const MotdTable table = ShippedMotd();
  const std::size_t rank = ArmoryNewsRank(table);
  const MotdNews& news = table.news()[rank];
  CHECK(news.command == "/armurerie");
  CHECK(moonclient::IsArmoryCommand(news.command));
  CHECK(news.url.empty());

  const TempDirectory folder;
  MotdStage stage;
  MotdWindows windows;
  stage.See(folder.path(), ShippedMotd());
  stage.StartSession(windows, kNewsDay);
  windows.open_asked = true;
  stage.Advance(windows, {}, kNowMs);
  REQUIRE(windows.view.news.size() == table.news().size());
  CHECK_FALSE(windows.view.news[rank].button.empty());
  windows.answer.button_of = rank;
  stage.Advance(windows, {}, kNowMs);
  CHECK(stage.TakeCommand() == "/armurerie");
}

TEST_CASE("La nouveauté de l'armurerie se lit dans les trois langues, chacune avec sa commande",
          "[app][armory]") {
  const MotdTable table = ShippedMotd();
  const MotdNews& news = table.news()[ArmoryNewsRank(table)];
  const std::vector<std::pair<std::string_view, std::string_view>> commands = {
      {"fr", "/armurerie"}, {"en", "/armory"}, {"es", "/armeria"}};
  for (const auto& [language, command] : commands) {
    INFO(language);
    // ⚠ PAR LA LISTE ET NON PAR `In` : une langue absente retomberait sur le
    // français sans que rien ne le dise.
    CHECK(std::ranges::any_of(news.title.by_language, [&](const auto& written) {
      return written.first == language && !written.second.empty();
    }));
    const std::string_view text = news.text.In(language);
    // Une langue absente retomberait sur le français, qui nomme une autre commande.
    CHECK(text.find(command) != std::string_view::npos);
    CHECK(moonclient::IsArmoryCommand(command));
    // Plus un mot des réglages : la commande et l'icône suffisent.
    CHECK(text.find("Storage") == std::string_view::npos);
  }
}

TEST_CASE("Ouvrir l'armurerie : refusée, la fenêtre le dit, grise ses gestes et se redemande",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  // Le storage est ouvert : le serveur ne donne pas l'armurerie.
  bench.Verdict(ArmoryResult::kBusy);
  // Le refus s'éteint ; la fenêtre, restée ouverte, dit encore pourquoi rien ne
  // s'y fait.
  bench.now_ms += 2 * ro::sim::kArmoryOrderGraceMs;
  bench.Do({});
  {
    const ArmoryView& view = bench.Compose();
    CHECK(bench.state.open);
    CHECK(view.notice.empty());
    CHECK(view.unheld);
    CHECK_FALSE(view.loading);
    CHECK(ro::ui::ArmoryGesturesShut(view));
    CHECK(view.retry_offered);
  }
  // Retaper la commande la redemande, et la fenêtre charge.
  bench.Open();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  {
    const ArmoryView& view = bench.Compose();
    CHECK(view.loading);
    CHECK_FALSE(view.unheld);
    CHECK_FALSE(view.retry_offered);
  }
  // « Réessayer » aussi, après un second refus.
  bench.Verdict(ArmoryResult::kBusy);
  bench.Do({.verb = ArmoryVerb::kRetry});
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.ServeList();
  const ArmoryView& view = bench.Compose();
  CHECK_FALSE(view.unheld);
  CHECK_FALSE(ro::ui::ArmoryGesturesShut(view));
  CHECK(view.pieces.size() == kOneSword.size());
}

TEST_CASE("Ouvrir l'armurerie : trop rapide, l'ouverture se rejoue seule à son pas",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.Verdict(ArmoryResult::kTooFast);
  {
    const ArmoryView& view = bench.Compose();
    CHECK(view.loading);
    CHECK_FALSE(view.unheld);
    CHECK(view.notice.empty());
    // PENDANT LE REJEU, la session ne tient rien : aucun geste, ni de la
    // fenêtre ni du sac.
    CHECK(ro::ui::ArmoryGesturesShut(view));
    CHECK_FALSE(bench.desk.AcceptsPieces());
  }
  bench.now_ms += ro::sim::kArmoryOpenCadenceMs - 1;
  bench.Do({});
  CHECK(bench.Silent());
  CHECK(ro::ui::ArmoryGesturesShut(bench.Compose()));
  bench.now_ms += 1;
  bench.Do({});
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.ServeList();
  CHECK(bench.desk.armory().open());
  CHECK_FALSE(ro::ui::ArmoryGesturesShut(bench.Compose()));
  CHECK(bench.desk.AcceptsPieces());
}

TEST_CASE("Le sac n'envoie à l'armurerie que fenêtre ouverte, servie et tenue", "[app][armory]") {
  Bench bench;
  // Fermée : rien, quelle que soit la dernière vue.
  CHECK_FALSE(bench.desk.AcceptsFromBag(bench.state, bench.world));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  // Ouverte, l'ouverture en vol : rien encore.
  static_cast<void>(bench.Compose());
  CHECK_FALSE(bench.desk.AcceptsFromBag(bench.state, bench.world));
  bench.ServeList();
  static_cast<void>(bench.Compose());
  CHECK(bench.desk.AcceptsFromBag(bench.state, bench.world));
  // Le serveur cesse de la servir : rien, même tenue.
  bench.world.session().armory_protocol = 0;
  CHECK_FALSE(bench.desk.AcceptsFromBag(bench.state, bench.world));
  bench.world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
  // Refermée : la vue composée tenue ne compte plus.
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  CHECK_FALSE(bench.desk.AcceptsFromBag(bench.state, bench.world));
}

TEST_CASE("Ouvrir l'armurerie : un rejeu qui ne part pas ne se retente pas à chaque image",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.Verdict(ArmoryResult::kTooFast);
  REQUIRE(bench.desk.armory().open_replay_pending());
  // Le serveur cesse de servir l'armurerie avant le rejeu : il ne part pas,
  // se dit, et s'abandonne.
  bench.world.session().armory_protocol = 0;
  bench.now_ms += ro::sim::kArmoryOpenCadenceMs;
  bench.Do({});
  CHECK_FALSE(bench.desk.armory().open_replay_pending());
  CHECK_FALSE(bench.desk.armory().OpenReplayDue(bench.now_ms));
  const ArmoryView& view = bench.Compose();
  CHECK_FALSE(view.notice.empty());
  CHECK(view.unheld);
  CHECK(view.retry_offered);
}

TEST_CASE("Ouvrir l'armurerie : sans réponse, la fenêtre le dit au bout du délai de grâce",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  // En attendant sa réponse, rien ne se fait.
  CHECK(ro::ui::ArmoryGesturesShut(bench.Compose()));
  CHECK_FALSE(bench.desk.AcceptsPieces());
  bench.now_ms += ro::sim::kArmoryOrderGraceMs;
  bench.Do({});
  const ArmoryView& view = bench.Compose();
  CHECK(view.unheld);
  CHECK(view.retry_offered);
  CHECK(view.notice == "Le serveur n'a pas répondu à temps : réessayez dans un instant.");
}

TEST_CASE("Refermer l'armurerie rend le verrou tout de suite, fenêtre dessinée ou non",
          "[app][armory]") {
  Bench bench;
  SECTION("par sa touche, interface masquée : ni dessin ni image") {
    bench.Toggle();
    REQUIRE(bench.Asked(ArmoryCommand::kOpen));
    bench.ServeList();
    bench.Toggle();
    CHECK_FALSE(bench.state.open);
    CHECK(bench.Asked(ArmoryCommand::kClose));
    // La fenêtre revenue ne redit rien.
    bench.Do({.verb = ArmoryVerb::kClose});
    CHECK(bench.Silent());
  }
  SECTION("par une autre main, qui ne fait que baisser l'interrupteur") {
    bench.Toggle();
    REQUIRE(bench.Asked(ArmoryCommand::kOpen));
    bench.ServeList();
    bench.state.open = false;
    bench.Do({});
    CHECK(bench.Asked(ArmoryCommand::kClose));
    bench.Do({});
    CHECK(bench.Silent());
  }
  SECTION("pendant que l'ouverture est encore en vol") {
    bench.Toggle();
    REQUIRE(bench.Asked(ArmoryCommand::kOpen));
    bench.Toggle();
    CHECK(bench.Asked(ArmoryCommand::kClose));
  }
}

TEST_CASE("Une fermeture partie pendant un changement de carte se redit à l'arrivée",
          "[app][armory]") {
  Bench bench;
  // Rien de fermé : l'arrivée ne dit rien.
  bench.desk.NoteMapLoaded(bench.link, bench.world, bench.now_ms);
  CHECK(bench.Silent());
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.ServeList(bench.open_serial);
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  // Le serveur a pu la taire : elle se redit, une fois.
  bench.desk.NoteMapLoaded(bench.link, bench.world, bench.now_ms);
  CHECK(bench.Asked(ArmoryCommand::kClose));
  bench.desk.NoteMapLoaded(bench.link, bench.world, bench.now_ms);
  CHECK(bench.Silent());

  // Refermée puis redemandée avant l'arrivée : la fermeture ne se redit
  // pas, elle rendrait le verrou que la nouvelle ouverture a pu prendre.
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.desk.NoteMapLoaded(bench.link, bench.world, bench.now_ms);
  CHECK(bench.Silent());
}

TEST_CASE("Un changement de serveur de zone oublie l'armurerie, et la prise suivante est servie",
          "[app][armory]") {
  Bench bench;
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  // L'ouverture est encore en vol quand la partie change de serveur.
  bench.desk.Forget(bench.state, false);
  CHECK_FALSE(bench.state.open);
  CHECK(bench.Silent());
  // Le nouveau serveur sert la prise suivante : sa liste ne s'écarte pas.
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.ServeList(bench.open_serial);
  CHECK(bench.desk.armory().open());
  CHECK_FALSE(bench.desk.armory().list_incomplete());
  CHECK(bench.Compose().pieces.size() == kOneSword.size());
  bench.Do({});
  CHECK(bench.Silent());
}

TEST_CASE("Refermer pendant l'ouverture : la liste qui lui répond ne rouvre rien",
          "[app][armory]") {
  Bench bench;
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  // Le serveur répond à l'ouverture, puis rend le verrou à la fermeture.
  bench.ServeList();
  CHECK_FALSE(bench.desk.armory().open());
  CHECK(bench.desk.armory().pieces().empty());
  // Rouverte, elle charge sans montrer l'ancienne liste comme l'actuelle.
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  {
    const ArmoryView& view = bench.Compose();
    CHECK(view.loading);
    CHECK(view.pieces.empty());
  }
  bench.ServeList();
  CHECK(bench.desk.armory().open());
  CHECK(bench.Compose().pieces.size() == kOneSword.size());
}

TEST_CASE("Refermer après l'expiration de l'ouverture : sa liste tardive ne rouvre rien",
          "[app][armory]") {
  Bench bench;
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  // L'ouverture reste sans réponse au-delà du délai de grâce, puis la fenêtre
  // se referme : le verrou est rendu.
  bench.now_ms += ro::sim::kArmoryOrderGraceMs;
  bench.Do({});
  REQUIRE_FALSE(bench.desk.armory().InFlight(ArmoryCommand::kOpen, 0));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  // La réponse arrive enfin.
  bench.ServeList();
  CHECK_FALSE(bench.desk.armory().open());
  CHECK(bench.desk.armory().pieces().empty());
}

TEST_CASE("Une ouverture que le serveur a tue ne fait pas écarter les listes suivantes",
          "[app][armory]") {
  Bench bench;
  // Une rafale : la première ouverture reçoit sa réponse, la seconde aucune
  // — le serveur tait ses refus au-delà de sa cadence.
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  const std::uint32_t answered_serial = bench.open_serial;
  bench.ServeList(answered_serial);
  REQUIRE(bench.desk.armory().open());
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  CHECK(bench.open_serial != answered_serial);
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kClose));

  // LA RÉOUVERTURE : sa liste arrive derrière l'ouverture tue, que rien ne
  // distingue encore ; son verdict la nomme, et la liste se redemande une fois.
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.ServeList(bench.open_serial);
  CHECK(bench.desk.armory().open());
  CHECK(bench.desk.armory().list_incomplete());
  bench.Do({});
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.ServeList(bench.open_serial);
  CHECK_FALSE(bench.desk.armory().list_incomplete());
  CHECK(bench.Compose().pieces.size() == kOneSword.size());
  CHECK(bench.Compose().notice.empty());

  // ET PLUS RIEN NE DÉRIVE : la prise suivante reçoit sa liste du premier coup.
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.ServeList(bench.open_serial);
  CHECK(bench.desk.armory().open());
  CHECK_FALSE(bench.desk.armory().list_incomplete());
  CHECK(bench.Compose().pieces.size() == kOneSword.size());
  bench.Do({});
  CHECK(bench.Silent());
}

TEST_CASE("Une liste écartée se redemande en chargeant, sans se dire incomplète", "[app][armory]") {
  Bench bench;
  // Une ouverture tue, abandonnée, puis la réouverture : sa liste arrive
  // derrière la première, et s'écarte.
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.ServeList(bench.open_serial);
  REQUIRE(bench.desk.armory().list_incomplete());
  bench.Do({});
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  {
    const ArmoryView& view = bench.Compose();
    CHECK(view.loading);
    CHECK_FALSE(view.incomplete);
    CHECK_FALSE(view.retry_offered);
    CHECK(ro::ui::ArmoryGesturesShut(view));
  }
  // Refusée pour sa vitesse, la redemande attend son pas, et charge encore.
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen),
                                 .result = Wire(ArmoryResult::kTooFast),
                                 .arg = bench.open_serial}));
  REQUIRE(bench.desk.armory().open_replay_pending());
  {
    const ArmoryView& view = bench.Compose();
    CHECK(view.loading);
    CHECK_FALSE(view.incomplete);
    CHECK(ro::ui::ArmoryGesturesShut(view));
    CHECK_FALSE(bench.desk.AcceptsPieces());
  }
  bench.now_ms += ro::sim::kArmoryOpenCadenceMs;
  bench.Do({});
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.ServeList(bench.open_serial);
  const ArmoryView& view = bench.Compose();
  CHECK_FALSE(view.loading);
  CHECK_FALSE(view.incomplete);
  CHECK_FALSE(ro::ui::ArmoryGesturesShut(view));
  CHECK(view.pieces.size() == kOneSword.size());
}

TEST_CASE("Une liste écartée qui s'éternise ne fait pas expirer l'ouverture qui attend",
          "[app][armory]") {
  Bench bench;
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  const std::uint32_t abandoned_serial = bench.open_serial;
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  // La liste de l'ouverture abandonnée commence, et dure au-delà du délai
  // de grâce de la nouvelle.
  const auto total = static_cast<std::uint16_t>(kOneSword.size());
  bench.Feed(ArmoryListStartFrame(total, kMaxPieces, {}));
  REQUIRE_FALSE(bench.desk.armory().receiving());
  bench.now_ms += ro::sim::kArmoryOrderGraceMs;
  bench.Do({});
  CHECK(bench.desk.armory().InFlight(ArmoryCommand::kOpen, 0));
  {
    const ArmoryView& view = bench.Compose();
    CHECK(view.loading);
    CHECK_FALSE(view.unheld);
    CHECK(view.notice.empty());
  }
  bench.Feed(ArmoryListFrame(kOneSword));
  bench.Feed(ArmoryListEndFrame(total));
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kOpen), .arg = abandoned_serial, .count = total}));
  // La nouvelle reçoit sa liste.
  bench.ServeList(bench.open_serial);
  CHECK(bench.desk.armory().open());
  CHECK_FALSE(bench.desk.armory().list_incomplete());
  CHECK(bench.Compose().pieces.size() == kOneSword.size());
}

TEST_CASE("Rouvrir aussitôt : la réponse de l'ouverture abandonnée ne vaut pas pour la nouvelle",
          "[app][armory]") {
  Bench bench;
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  // LA RÉPONSE DE LA PREMIÈRE : ni la liste ni le verdict ne comptent, et la
  // nouvelle ouverture attend toujours la sienne.
  bench.ServeList();
  CHECK_FALSE(bench.desk.armory().open());
  CHECK(bench.desk.armory().pieces().empty());
  CHECK(bench.desk.armory().InFlight(ArmoryCommand::kOpen, 0));
  CHECK(bench.Compose().loading);
  CHECK(bench.Compose().notice.empty());
  // La sienne arrive.
  bench.ServeList();
  CHECK(bench.desk.armory().open());
  CHECK_FALSE(bench.desk.armory().InFlight(ArmoryCommand::kOpen, 0));
  CHECK(bench.Compose().pieces.size() == kOneSword.size());
}

TEST_CASE("Le verdict tardif d'une ouverture expirée ne lève pas celle qui l'a relayée",
          "[app][armory]") {
  Bench bench;
  bench.Toggle();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  const std::uint32_t expired_serial = bench.open_serial;
  // Sans réponse au bout du délai de grâce, puis « Réessayer ».
  bench.now_ms += ro::sim::kArmoryOrderGraceMs;
  bench.Do({});
  REQUIRE(bench.Compose().retry_offered);
  bench.Do({.verb = ArmoryVerb::kRetry});
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  REQUIRE(bench.open_serial != expired_serial);

  SECTION("refusée pour sa vitesse : rien ne se rejoue, et rien ne se dit") {
    bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen),
                                   .result = Wire(ArmoryResult::kTooFast),
                                   .arg = expired_serial}));
    CHECK(bench.desk.armory().InFlight(ArmoryCommand::kOpen, 0));
    CHECK_FALSE(bench.desk.armory().open_replay_pending());
    const ArmoryView& view = bench.Compose();
    CHECK(view.loading);
    CHECK(view.notice.find(moonclient::ArmoryRefusalText(ArmoryResult::kTooFast)) ==
          std::string::npos);
    bench.now_ms += ro::sim::kArmoryOpenCadenceMs;
    bench.Do({});
    CHECK(bench.Silent());
  }
  SECTION("servie : la commande de la plus récente reste en vol") {
    bench.ServeList(expired_serial);
    CHECK(bench.desk.armory().open());
    CHECK(bench.desk.armory().InFlight(ArmoryCommand::kOpen, 0));
  }
  // La plus récente reçoit sa liste, une seule fois.
  bench.ServeList(bench.open_serial);
  CHECK(bench.desk.armory().open());
  CHECK_FALSE(bench.desk.armory().InFlight(ArmoryCommand::kOpen, 0));
  CHECK(bench.Compose().pieces.size() == kOneSword.size());
  bench.Do({});
  CHECK(bench.Silent());
}

TEST_CASE("Une ouverture qui échoue alors que la session tenait l'armurerie la lui retire",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.ServeList();
  bench.Do({.verb = ArmoryVerb::kRetry});
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  // Ses listes ont échoué : le serveur a rendu le verrou.
  bench.Verdict(ArmoryResult::kFail);
  CHECK_FALSE(bench.desk.armory().open());
  const ArmoryView& view = bench.Compose();
  CHECK(view.pieces.empty());
  CHECK(view.unheld);
  CHECK(view.retry_offered);
}

TEST_CASE("Le nom d'un set neuf se trouve même quand le catalogue n'a pas de place pour le rang",
          "[app][armory]") {
  const FrenchAfter french_after;
  const TempDirectory folder;
  const std::filesystem::path catalogue = folder.path() / "xx.txt";
  {
    std::ofstream written(catalogue, std::ios::binary);
    written << "fr: Set {}\ntr: Ensemble\n";
  }
  REQUIRE(ro::core::LoadLanguage(catalogue, "xx").has_value());
  Bench bench;
  bench.Open();
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.ServeList();
  bench.Feed(ArmorySetListFrame(
      kMaxSets, std::vector<ArmorySetSpec>{{.set_no = 1, .order = 1, .name = "Ensemble"}}));
  bench.Do({.verb = ArmoryVerb::kCreateSet});
  CHECK(bench.server.Receive(ro::proto::CzMoonlightArmoryCmdName::kWireSize) ==
        ArmoryNamedCommandFrame(Wire(ArmoryCommand::kSetCreate), 0, "Set 2"));
}
