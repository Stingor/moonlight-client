// CE QUI OUVRE L'ARMURERIE, hors de sa touche : le bouton des réglages et
// `/armurerie`, qui passent tous deux par `ArmoryDesk::Open`, et la nouveauté
// de l'accueil, dont le bouton tape cette commande.
//
// 🔴 OUVRIR NE REFERME JAMAIS : une demande tapée ou cliquée qui fermerait la
// fenêtre se lirait comme une commande ratée. Et sans la règle du serveur, rien
// ne part et la conversation dit pourquoi.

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

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/sim/armory.h"
#include "ro/sim/world.h"

#include "chat/opening_commands.h"
#include "chat/slash_commands.h"
#include "items/armory_desk.h"
#include "motd/motd_stage.h"
#include "motd/motd_table.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/temp_directory.h"

using moonclient::ArmoryDesk;
using moonclient::MotdNews;
using moonclient::MotdStage;
using moonclient::MotdTable;
using moonclient::MotdWindows;
using ro::sim::ArmoryCommand;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::TempDirectory;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint32_t kNowMs = 10'000;
// Assez court pour qu'un essai qui n'attend RIEN ne traîne pas.
constexpr int kSilenceMs = 150;
constexpr std::string_view kArmoryNewsId = "2026-12-05-armurerie";
constexpr std::string_view kNewsDay = "2026-12-05";

struct Bench {
  LoopbackServer server;
  ro::net::Connection link;
  ro::sim::World world;
  ArmoryWindowState state;
  ArmoryDesk desk;

  Bench() : link(ro::test::Connect(server)) {
    world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
  }

  [[nodiscard]] std::vector<std::uint8_t> Command(int timeout_ms = 2000) {
    return server.Receive(ArmoryCommandFrame(0, 0).size(), timeout_ms);
  }
  [[nodiscard]] bool Silent() { return Command(kSilenceMs).empty(); }
  void Open() { desk.Open(state, link, world, kNowMs); }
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
