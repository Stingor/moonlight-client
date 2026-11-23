// LE JOURNAL DES QUÊTES ET LE PANNEAU DE SUIVI, dans la boucle de la partie :
// leur image, puis ce qu'ils demandent ailleurs — guider, ouvrir la fiche d'un
// monstre, décrire un item, suivre une adresse, signaler un bug, et le `@warp`
// du staff.

#include <ctime>
#include <optional>
#include <string>
#include <utility>

#include "character/staff_view.h"
#include "chat/chat_quest_link.h"
#include "game/game.h"
#include "game/quest_stage.h"
#include "game/tracker_stage.h"
#include "game/ui_window_rounds.h"
#include "world/monster_sheet.h"

namespace moonclient {

void Game::AdvanceQuests(std::uint32_t now_ms) {
  // ⚠ APRÈS LES SUCCÈS : le suivi range les entrées qu'ils viennent de composer.
  const auto now_unix_s = static_cast<std::int64_t>(std::time(nullptr));
  windows_.quests->staff_tools = Rights().staff_tools;
  windows_.quests->link_facts = ItemLinkFactsNow();
  pieces_.quests->Advance(windows_.quests, windows_.tracker, link_, world_, now_unix_s, now_ms);
  pieces_.tracker->Advance(windows_.tracker, pieces_.quests, windows_.quests,
                           windows_.achievements);

  if (const std::optional<ro::ui::RichPlace> place = pieces_.quests->TakeGuide();
      place.has_value()) {
    // LE MÊME GUIDAGE QU'UN LIEN DE LIEU : le trajet sur la minimap, la
    // destination écrite dans la conversation.
    FollowPlaceLink(*place, now_ms);
  }
  if (const std::optional<ro::ui::RichPlace> place = pieces_.quests->TakeWarp();
      place.has_value()) {
    SendStaffWarp(PlaceLink{.map = place->map, .x = place->x, .y = place->y}, Rights(), link_,
                  world_);
  }
  // LE MENU D'UN LIEU DE LA DESCRIPTION : les gestes de tout lien de lieu.
  if (const std::optional<ro::ui::QuestPlaceGesture> asked = pieces_.quests->TakePlaceGesture();
      asked.has_value()) {
    const ro::ui::RichPlace& place = asked->place;
    FollowPlaceGesture(asked->gesture, PlaceLink{.map = place.map, .x = place.x, .y = place.y},
                       now_ms);
  }
  if (std::string address = pieces_.quests->TakeAddress(); !address.empty()) {
    FollowDescriptionLink(
        ro::ui::DescriptionWindowAction{.followed = std::move(address),
                                        .followed_kind = ro::ui::RichLinkKind::kAddress},
        now_ms);
  }
  if (const std::uint32_t monster = pieces_.quests->TakeMonster();
      monster != 0 && monster_sheet_.has_value()) {
    monster_sheet_->Open(windows_.monster_sheet->state, monster, /*by_view=*/false);
  }
  // UN MAJ+CLIC DANS LE JOURNAL : le lien de la quête, de l'affiche ou de
  // l'étape, posé dans la saisie.
  if (const std::optional<QuestLinkKey> shared = pieces_.quests->TakeShare(); shared.has_value()) {
    if (PendingChatLink posed = QuestPendingLink(*shared, pieces_.quests->link_book());
        !posed.shown.empty()) {
      static_cast<void>(PlaceInChatInput(std::move(posed)));
    }
  }
  if (pieces_.quests->TakeSettings()) {
    GameSettings::OpenOptionsAt(windows_, OptionSection::kQuestTracker);
  }
  // UNE RÉCOMPENSE se décrit, se relaie et s'interroge comme un butin ; un
  // monstre de la description, comme tout monstre de la base.
  ro::ui::ChatLinkAsk thing = pieces_.quests->TakeItemGesture();
  if (thing.hovered_id != 0 && thing.hovered_kind == ro::ui::ChatLinkKind::kMonster) {
    if (monster_sheet_.has_value()) {
      monster_sheet_->NoteHovered(thing.hovered_id, /*by_view=*/false);
    }
    thing.hovered_id = 0;
  }
  if (thing.kind == ro::ui::ChatLinkKind::kMonster) {
    if (thing.item_id != 0) {
      FollowMonsterGesture(thing.gesture, DatabaseMonsterLink(thing.item_id), /*by_view=*/false,
                           now_ms);
    }
    thing.item_id = 0;
    thing.gesture = ro::ui::ChatLinkGesture::kNothing;
  }
  FollowCatalogItem(thing, now_ms);
  if (std::optional<BugReportContext> report = pieces_.quests->TakeBugReport();
      report.has_value()) {
    AskBugReport(windows_.bug_report, std::move(*report));
  }
}

}  // namespace moonclient
