// Les onglets des panneaux — le compteur de dégâts, l'historique du
// presse-papiers : rangés parmi ceux de la conversation, ils en sortent pour
// redevenir leur fenêtre.

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "chat/chat_tab_file.h"
#include "chat/chat_tabs.h"
#include "support/temp_directory.h"

namespace {

using moonclient::ChatTab;
using moonclient::ChatTabContent;
using moonclient::ChatTabs;

[[nodiscard]] bool IsMeter(const ChatTab& tab) {
  return tab.content == ChatTabContent::kDamageMeter;
}

}  // namespace

TEST_CASE("Onglet compteur : il se range à la place visée, une seule fois", "[app][onglets]") {
  ChatTabs tabs;
  tabs.Add("Guilde");
  REQUIRE_FALSE(tabs.PanelRank(ChatTabContent::kDamageMeter).has_value());

  // Devant « Guilde », dans la principale.
  tabs.DockPanel(ChatTabContent::kDamageMeter, "DPS", 0, 1);
  REQUIRE(tabs.PanelRank(ChatTabContent::kDamageMeter) == std::optional<std::size_t>(1));
  CHECK(tabs.count() == 3);
  CHECK(tabs.tabs()[1].accepted == 0);

  // ⚠ LE RANGER DE NOUVEAU LE DÉPLACE, il n'en fait pas un second.
  tabs.DockPanel(ChatTabContent::kDamageMeter, "DPS", 0, tabs.count());
  CHECK(tabs.count() == 3);
  CHECK(tabs.PanelRank(ChatTabContent::kDamageMeter) == std::optional<std::size_t>(2));
}

TEST_CASE("Onglet compteur : il prend le verrou de sa fenêtre", "[app][onglets]") {
  ChatTabs tabs;
  tabs.SetGroupLocked(0, true);
  tabs.DockPanel(ChatTabContent::kDamageMeter, "DPS", 0, tabs.count());
  REQUIRE(tabs.PanelRank(ChatTabContent::kDamageMeter).has_value());
  CHECK(tabs.tabs()[*tabs.PanelRank(ChatTabContent::kDamageMeter)].locked);
}

TEST_CASE("Onglet compteur : une fenêtre disparue se lit comme la principale", "[app][onglets]") {
  ChatTabs tabs;
  tabs.DockPanel(ChatTabContent::kDamageMeter, "DPS", 42, tabs.count());
  REQUIRE(tabs.PanelRank(ChatTabContent::kDamageMeter).has_value());
  CHECK(tabs.tabs()[*tabs.PanelRank(ChatTabContent::kDamageMeter)].group == 0);
}

TEST_CASE("Onglet compteur : il ne compte pas comme un fil", "[app][onglets]") {
  ChatTabs tabs;
  tabs.DockPanel(ChatTabContent::kDamageMeter, "DPS", 0, tabs.count());
  // Le seul fil ne se retire pas, même avec le compteur à côté : il ne
  // resterait rien à lire.
  tabs.Remove(0);
  CHECK(tabs.count() == 2);
  // Le compteur, lui, se retire.
  tabs.Remove(*tabs.PanelRank(ChatTabContent::kDamageMeter));
  CHECK(tabs.count() == 1);
  CHECK_FALSE(tabs.PanelRank(ChatTabContent::kDamageMeter).has_value());
}

TEST_CASE("Onglet compteur : seul dans une flottante, il la quitte", "[app][onglets]") {
  ChatTabs tabs;
  tabs.Add("Groupe");
  tabs.DockPanel(ChatTabContent::kDamageMeter, "DPS", 0, tabs.count());
  CHECK_FALSE((tabs.LonePanel() == ChatTabContent::kDamageMeter));
  // Sorti dans une fenêtre à lui : rien d'autre ne la justifie.
  const std::uint32_t floating = tabs.Detach(*tabs.PanelRank(ChatTabContent::kDamageMeter));
  REQUIRE(floating != 0);
  CHECK((tabs.LonePanel() == ChatTabContent::kDamageMeter));
  // Rejoint par un fil, il y reste.
  tabs.Attach(1, floating);
  CHECK_FALSE((tabs.LonePanel() == ChatTabContent::kDamageMeter));
  tabs.UndockPanel(ChatTabContent::kDamageMeter);
  CHECK_FALSE(tabs.PanelRank(ChatTabContent::kDamageMeter).has_value());
  CHECK(tabs.count() == 2);
}

TEST_CASE("Onglet compteur : il se relit tel qu'on l'a rangé", "[app][onglets]") {
  const ro::test_support::TempDirectory folder;
  ChatTabs written;
  written.Add("Guilde");
  written.DockPanel(ChatTabContent::kDamageMeter, "DPS", 0, 1);
  REQUIRE(moonclient::SaveChatTabs(folder.path(), written));

  ChatTabs read;
  moonclient::LoadChatTabs(folder.path(), read);
  REQUIRE(read.count() == 3);
  CHECK_FALSE(IsMeter(read.tabs()[0]));
  CHECK(IsMeter(read.tabs()[1]));
  CHECK(read.tabs()[1].accepted == 0);
  CHECK_FALSE(IsMeter(read.tabs()[2]));
}

TEST_CASE("Onglet compteur : une relecture sans fil, ou à deux compteurs, se corrige",
          "[app][onglets]") {
  ChatTabs tabs;
  // ⚠ SANS AUCUN FIL, la liste est refusée : il ne resterait rien à lire.
  tabs.Replace({ChatTab{.name = "DPS", .content = ChatTabContent::kDamageMeter}});
  REQUIRE(tabs.count() == 1);
  CHECK_FALSE(IsMeter(tabs.tabs()[0]));

  // Deux compteurs : le premier rangé l'emporte.
  std::vector<ChatTab> doubled;
  doubled.push_back(ChatTab{.name = "Tout", .accepted = moonclient::EveryChatType()});
  doubled.push_back(ChatTab{.name = "DPS", .content = ChatTabContent::kDamageMeter, .group = 0});
  doubled.push_back(ChatTab{.name = "DPS bis", .content = ChatTabContent::kDamageMeter});
  tabs.Replace(std::move(doubled));
  REQUIRE(tabs.count() == 2);
  CHECK(tabs.tabs()[1].name == "DPS");
}

TEST_CASE("Onglet compteur : le profil de disposition le sort, puis le remet à sa place",
          "[app][onglets][disposition]") {
  ChatTabs tabs;
  tabs.Add("Guilde");
  tabs.DockPanel(ChatTabContent::kDamageMeter, "DPS", 0, 1);
  REQUIRE(tabs.PanelRank(ChatTabContent::kDamageMeter) == std::optional<std::size_t>(1));

  // Un profil posé le veut flottant : il sort.
  CHECK_FALSE(
      tabs.FollowPanelDock(ChatTabContent::kDamageMeter, /*wanted=*/false, /*seen=*/true, "DPS"));
  CHECK_FALSE(tabs.PanelRank(ChatTabContent::kDamageMeter).has_value());
  CHECK(tabs.count() == 2);

  // Un autre le veut rangé : il revient entre les deux fils, là où il était.
  CHECK(tabs.FollowPanelDock(ChatTabContent::kDamageMeter, /*wanted=*/true, /*seen=*/false, "DPS"));
  CHECK(tabs.PanelRank(ChatTabContent::kDamageMeter) == std::optional<std::size_t>(1));
}

TEST_CASE("Onglet compteur : jamais rangé, le profil le range au bout de la principale",
          "[app][onglets][disposition]") {
  ChatTabs tabs;
  tabs.Add("Guilde");
  CHECK(tabs.FollowPanelDock(ChatTabContent::kDamageMeter, /*wanted=*/true, /*seen=*/false, "DPS"));
  REQUIRE(tabs.PanelRank(ChatTabContent::kDamageMeter) == std::optional<std::size_t>(2));
  CHECK(tabs.tabs()[2].group == 0);
}

TEST_CASE("Onglet compteur : sans profil posé, les gestes du joueur ont la main",
          "[app][onglets][disposition]") {
  // L'interrupteur n'a pas changé depuis l'image d'avant : c'est lui qui
  // recopie les onglets, et non l'inverse.
  ChatTabs tabs;
  tabs.DockPanel(ChatTabContent::kDamageMeter, "DPS", 0, tabs.count());
  CHECK(
      tabs.FollowPanelDock(ChatTabContent::kDamageMeter, /*wanted=*/false, /*seen=*/false, "DPS"));
  CHECK(tabs.PanelRank(ChatTabContent::kDamageMeter).has_value());

  tabs.UndockPanel(ChatTabContent::kDamageMeter);
  CHECK_FALSE(
      tabs.FollowPanelDock(ChatTabContent::kDamageMeter, /*wanted=*/true, /*seen=*/true, "DPS"));
  CHECK_FALSE(tabs.PanelRank(ChatTabContent::kDamageMeter).has_value());
}

TEST_CASE("Onglet compteur : le couper ne le sort plus du fichier commun",
          "[app][onglets][disposition]") {
  // Éteint dans les réglages d'un personnage, le compteur se cache : le profil
  // de disposition, inchangé, le garde rangé, et le fichier des onglets — que
  // tous les personnages lisent — le porte toujours.
  const ro::test_support::TempDirectory folder;
  ChatTabs tabs;
  tabs.Add("Guilde");
  tabs.DockPanel(ChatTabContent::kDamageMeter, "DPS", 0, 1);
  CHECK(tabs.FollowPanelDock(ChatTabContent::kDamageMeter, /*wanted=*/true, /*seen=*/true, "DPS"));
  REQUIRE(moonclient::SaveChatTabs(folder.path(), tabs));

  ChatTabs read;
  moonclient::LoadChatTabs(folder.path(), read);
  REQUIRE(read.PanelRank(ChatTabContent::kDamageMeter).has_value());
  CHECK(*read.PanelRank(ChatTabContent::kDamageMeter) == 1);
}

TEST_CASE("Onglet presse-papiers : il se range à côté du compteur, chacun à sa place",
          "[app][onglets]") {
  ChatTabs tabs;
  tabs.Add("Guilde");
  tabs.DockPanel(ChatTabContent::kDamageMeter, "DPS", 0, 1);
  tabs.DockPanel(ChatTabContent::kClipboard, "Presse-papiers", 0, tabs.count());
  REQUIRE(tabs.count() == 4);
  CHECK(tabs.PanelRank(ChatTabContent::kDamageMeter) == std::optional<std::size_t>(1));
  CHECK(tabs.PanelRank(ChatTabContent::kClipboard) == std::optional<std::size_t>(3));
  // Ranger encore le déplace, il ne se double pas.
  tabs.DockPanel(ChatTabContent::kClipboard, "Presse-papiers", 0, 0);
  CHECK(tabs.count() == 4);
  CHECK(tabs.PanelRank(ChatTabContent::kClipboard) == std::optional<std::size_t>(0));

  // Chacun retient SA place : sortir l'un ne déplace pas le retour de l'autre.
  tabs.UndockPanel(ChatTabContent::kClipboard);
  tabs.UndockPanel(ChatTabContent::kDamageMeter);
  REQUIRE(tabs.count() == 2);
  tabs.RedockPanel(ChatTabContent::kClipboard, "Presse-papiers");
  tabs.RedockPanel(ChatTabContent::kDamageMeter, "DPS");
  CHECK(tabs.PanelRank(ChatTabContent::kClipboard) == std::optional<std::size_t>(0));
  CHECK(tabs.PanelRank(ChatTabContent::kDamageMeter) == std::optional<std::size_t>(1));
}

TEST_CASE("Onglet presse-papiers : seul dans une flottante, il la quitte", "[app][onglets]") {
  ChatTabs tabs;
  tabs.DockPanel(ChatTabContent::kClipboard, "Presse-papiers", 0, tabs.count());
  CHECK_FALSE(tabs.LonePanel().has_value());
  static_cast<void>(tabs.Detach(*tabs.PanelRank(ChatTabContent::kClipboard)));
  CHECK(tabs.LonePanel() == ChatTabContent::kClipboard);
}

TEST_CASE("Onglet presse-papiers : il se relit tel qu'on l'a rangé, une seule fois",
          "[app][onglets]") {
  const ro::test_support::TempDirectory folder;
  ChatTabs written;
  written.DockPanel(ChatTabContent::kClipboard, "Presse-papiers", 0, 0);
  written.DockPanel(ChatTabContent::kDamageMeter, "DPS", 0, written.count());
  REQUIRE(moonclient::SaveChatTabs(folder.path(), written));

  ChatTabs read;
  moonclient::LoadChatTabs(folder.path(), read);
  REQUIRE(read.count() == 3);
  CHECK(read.tabs()[0].content == ChatTabContent::kClipboard);
  CHECK(read.tabs()[0].accepted == 0);
  CHECK(read.tabs()[1].content == ChatTabContent::kLog);
  CHECK(read.tabs()[2].content == ChatTabContent::kDamageMeter);

  // Deux onglets d'historique : le premier l'emporte, le compteur n'y perd rien.
  std::vector<ChatTab> doubled;
  doubled.push_back(ChatTab{.name = "Tout", .accepted = moonclient::EveryChatType()});
  doubled.push_back(ChatTab{.name = "Copies", .content = ChatTabContent::kClipboard});
  doubled.push_back(ChatTab{.name = "DPS", .content = ChatTabContent::kDamageMeter});
  doubled.push_back(ChatTab{.name = "Copies bis", .content = ChatTabContent::kClipboard});
  read.Replace(std::move(doubled));
  REQUIRE(read.count() == 3);
  CHECK(read.tabs()[1].name == "Copies");
  CHECK(read.tabs()[2].content == ChatTabContent::kDamageMeter);
}
