// LE LIEN D'UNE QUÊTE : la clé et la balise qui voyagent, ce que le lecteur en
// connaît, et la ligne du fil qui en fait un lien — ou du texte inerte.

#include "quest/quest_link.h"

#include <cstddef>
#include <optional>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/i18n.h"
#include "ro/ui/chat_link.h"
#include "ro/vfs/item_table.h"
#include "ro/vfs/item_words.h"

#include "chat/chat_item_link.h"
#include "chat/chat_quest_link.h"
#include "quest/quest_catalog.h"
#include "quest/recommended_catalog.h"

using moonclient::BuildQuestLink;
using moonclient::DecorateChatLine;
using moonclient::DecoratedChatLine;
using moonclient::ParseQuestLink;
using moonclient::ParseQuestLinkKey;
using moonclient::QuestCatalog;
using moonclient::QuestLink;
using moonclient::QuestLinkBook;
using moonclient::QuestLinkKey;
using moonclient::QuestLinkKind;
using moonclient::QuestLinkRead;
using moonclient::RecommendedCatalog;
using ro::ui::ChatLinkKind;

namespace {

constexpr const char* kQuests = R"(version: 1
quests:
  3135:
    title: "Nidhoggur's Nest"
)";

constexpr const char* kRecommended = R"(version: 1
language: en
recommended:
  113:
    title: "Episode 13.1: Ash Vacuum"
    chain:
      steps:
        report: { title: Report, quests: [3094] }
        guardian: { title: Guardian of Yggdrasil, quests: [3135, 3136], after: [report] }
      lines:
      - { key: main, color: "1D9E75", stops: [report, guardian] }
)";

struct Books {
  QuestCatalog quests = *QuestCatalog::Parse(kQuests, "en");
  RecommendedCatalog recommended = *RecommendedCatalog::Parse(kRecommended, "en");
  [[nodiscard]] QuestLinkBook book() const {
    return QuestLinkBook{.quests = &quests, .recommended = &recommended};
  }
};

[[nodiscard]] std::string Shown(const DecoratedChatLine& line, std::size_t rank) {
  return line.text.substr(line.links[rank].offset, line.links[rank].length);
}

}  // namespace

TEST_CASE("Lien de quête : la clé se lit et s'écrit", "[app][lien]") {
  const std::optional<QuestLinkKey> step = ParseQuestLinkKey("r113.guardian");
  REQUIRE(step.has_value());
  CHECK(step->kind == QuestLinkKind::kRecommended);
  CHECK(step->id == 113);
  CHECK(step->step == "guardian");
  CHECK(moonclient::QuestLinkKeyText(*step) == "r113.guardian");

  const std::optional<QuestLinkKey> quest = ParseQuestLinkKey("q3135");
  REQUIRE(quest.has_value());
  CHECK(quest->kind == QuestLinkKind::kQuest);
  CHECK(moonclient::QuestLinkKeyText(*quest) == "q3135");

  CHECK(moonclient::QuestLinkKeyText(*ParseQuestLinkKey("r113")) == "r113");
  // Ni préfixe inconnu, ni identifiant nul ou illisible, ni étape vide.
  CHECK_FALSE(ParseQuestLinkKey("x113").has_value());
  CHECK_FALSE(ParseQuestLinkKey("q0").has_value());
  CHECK_FALSE(ParseQuestLinkKey("q12a").has_value());
  CHECK_FALSE(ParseQuestLinkKey("r113.").has_value());
  CHECK_FALSE(ParseQuestLinkKey("q").has_value());
  CHECK_FALSE(ParseQuestLinkKey("").has_value());
}

TEST_CASE("Lien de quête : la balise s'écrit et se relit, libellé à deux-points compris",
          "[app][lien]") {
  const std::string wire = BuildQuestLink(QuestLink{.key = "r113", .fallback = "Episode 13.1: X"});
  CHECK(wire == "<QSTL>r113:Episode 13.1: X</QSTL>");
  QuestLink back;
  std::size_t after = 0;
  REQUIRE(ParseQuestLink(wire, &back, &after) == QuestLinkRead::kRead);
  CHECK(back.key == "r113");
  CHECK(back.fallback == "Episode 13.1: X");
  CHECK(after == wire.size());
  // Une clé illisible, ou un libellé qui couperait la balise, ne s'écrit pas.
  CHECK(BuildQuestLink(QuestLink{.key = "zz", .fallback = "a"}).empty());
  CHECK(BuildQuestLink(QuestLink{.key = "q1", .fallback = "a</QSTL>"}).empty());
  CHECK(ParseQuestLink("<QSTL>q1:coupée", nullptr, &after) == QuestLinkRead::kUnclosed);
}

TEST_CASE("Lien de quête : le lecteur nomme ce qu'il connaît", "[app][lien]") {
  ro::core::UseFrench();
  const Books books;
  CHECK(moonclient::QuestLinkLabelOf("r113.guardian", books.book()) ==
        "[Quête: Guardian of Yggdrasil]");
  CHECK(moonclient::QuestLinkLabelOf("r113", books.book()) == "[Quête: Episode 13.1: Ash Vacuum]");
  CHECK(moonclient::QuestLinkLabelOf("q3135", books.book()) == "[Quête: Nidhoggur's Nest]");
  CHECK(moonclient::QuestLinkLabelOf("r113.absente", books.book()).empty());
  CHECK(moonclient::QuestLinkLabelOf("r999", books.book()).empty());
  CHECK(moonclient::QuestLinkLabelOf("q1", books.book()).empty());
  CHECK(moonclient::QuestLinkLabelOf("q3135", QuestLinkBook{}).empty());

  // Une quête absente du journal mène à l'étape de parcours qui la compte.
  const std::optional<QuestLinkKey> where =
      moonclient::RecommendedStepOfQuest(3136, books.recommended);
  REQUIRE(where.has_value());
  CHECK(where->id == 113);
  CHECK(where->step == "guardian");
  CHECK_FALSE(moonclient::RecommendedStepOfQuest(1, books.recommended).has_value());
}

TEST_CASE("Lien de quête : le fil en fait un lien, ou du texte inerte", "[app][lien]") {
  ro::core::UseFrench();
  const Books books;
  const QuestLinkBook book = books.book();
  const ro::vfs::ItemTable items;
  DecoratedChatLine out;
  REQUIRE(DecorateChatLine("voir <QSTL>r113.guardian:Gardien</QSTL> !", items, ro::vfs::ItemWords{},
                           &out, nullptr, nullptr, nullptr, nullptr, &book));
  CHECK(out.text == "voir [Quête: Guardian of Yggdrasil] !");
  REQUIRE(out.links.size() == 1);
  CHECK(out.links[0].kind == ChatLinkKind::kQuest);
  CHECK(Shown(out, 0) == "[Quête: Guardian of Yggdrasil]");
  CHECK(out.carried[0].quest_key == "r113.guardian");

  // Inconnue de ce lecteur : le libellé de repli, entre crochets, sans lien.
  REQUIRE(DecorateChatLine("<QSTL>q42:Ailleurs</QSTL>", items, ro::vfs::ItemWords{}, &out, nullptr,
                           nullptr, nullptr, nullptr, &book));
  CHECK(out.text == "[Ailleurs]");
  CHECK(out.links.empty());

  // Le lien posé dans la saisie : le libellé du fil, la balise qui partira.
  const moonclient::PendingChatLink posed =
      moonclient::QuestPendingLink(*ParseQuestLinkKey("q3135"), book);
  CHECK(posed.shown == "[Quête: Nidhoggur's Nest]");
  CHECK(posed.wire == "<QSTL>q3135:Nidhoggur's Nest</QSTL>");
  CHECK(posed.kind == ChatLinkKind::kQuest);
  CHECK(moonclient::QuestPendingLink(*ParseQuestLinkKey("q1"), book).shown.empty());
}
