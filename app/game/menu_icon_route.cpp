#include "game/menu_icon_route.h"

#include <optional>

#include "ro/render/camera.h"
#include "ro/render/sprite_catalog.h"
#include "ro/render/status_head_icon.h"
#include "ro/sim/world.h"
#include "ro/ui/armory_window.h"
#include "ro/vfs/cash_shop_words.h"

#include "game/achievement_stage.h"
#include "game/attendance_stage.h"
#include "game/battleground_stage.h"
#include "game/cash_shop_windows.h"
#include "game/hud_rounds.h"
#include "game/mail_stage.h"
#include "game/minigame_stage.h"
#include "game/navigation_windows.h"
#include "game/party_windows.h"
#include "game/quest_stage.h"
#include "game/skin_image_of.h"
#include "game/trade_windows.h"
#include "game/ui_stage.h"
#include "game/ui_window_rounds.h"
#include "game/ui_windows.h"
#include "input/key_action.h"
#include "mvp/mvp_tracker_stage.h"
#include "party/party_booking_board.h"
#include "world/actor_styles.h"
#include "world/actor_view.h"
#include "world/ranking_board.h"
#include "world/reputation_board.h"

namespace moonclient {

using ro::ui::MenuCommand;

namespace {

[[nodiscard]] MenuIconOpeners OpenersOf(const ro::ui::MenuIconsLook& look) {
  return MenuIconOpeners{.status_game_window = look.status_opens_game_window,
                         .equipment_game_window = look.equipment_opens_game_window};
}

}  // namespace

std::optional<ro::render::StatusHeadKey> StatusHeadKeyOf(const ro::sim::World& world,
                                                         const ActorStyles& styles,
                                                         std::uint32_t character_id) {
  const ro::sim::Actor* self = world.player();
  if (self == nullptr) {
    return std::nullopt;
  }
  const ro::render::ActorLook look = LookOf(*self);
  return ro::render::StatusHeadKey{.character_id = character_id,
                                   .job = look.job,
                                   .sex = look.sex,
                                   .hair = look.hair,
                                   .hair_palette = look.hair_palette,
                                   .style = styles.Worn(self->id),
                                   .gm_outfit = look.gm_outfit,
                                   .orc_head = look.orc_head};
}

MenuIconFacts MenuIconFactsOf(const ro::sim::World& world, const UiStage::Windows& windows,
                              GamePieces& pieces, const ActorStyles& styles,
                              std::uint32_t character_id) {
  const std::string_view cash_shop_name = ro::vfs::CashShopName(pieces.item_words);
  const ro::sim::Actor* self = world.player();
  MenuIconFacts facts{
      .doram = self != nullptr && ro::render::IsDoramJob(self->look.job),
      .map_name = world.map_name(),
      .mvp_tracker_enabled = windows.mvp_tracker->enabled,
      .status_points_waiting = ro::sim::StatusPointsSpendable(world.player_status()),
      .skill_points_waiting = ro::sim::SkillPointsSpendable(world.player_status()),
      .battleground_queued = windows.battleground->queued,
      .battleground_queued_name = windows.battleground->queued_name,
      .cash_shop_name = cash_shop_name};
  const auto open_when = [&facts](MenuCommand command, bool open) {
    if (open) {
      facts.open.push_back(command);
    }
  };
  // LE STATUT ET L'ÉQUIPEMENT S'ENFONCENT SUR CE QU'ILS OUVRENT : la fenêtre du
  // jeu, ou la fiche.
  if (windows.menu_icons->look != nullptr) {
    facts.openers = OpenersOf(*windows.menu_icons->look);
  }
  open_when(MenuCommand::kStatus, facts.openers.status_game_window ? windows.status->state.open
                                                                   : windows.character->open);
  open_when(MenuCommand::kEquipment, facts.openers.equipment_game_window
                                         ? windows.equip_window->state.open
                                         : windows.character->open);
  open_when(MenuCommand::kCraftAtlas, windows.craft_atlas->state.open);
  open_when(MenuCommand::kNavigation, windows.navigation->state.open);
  open_when(MenuCommand::kWorldMap, windows.navigation->world_map.open);
  open_when(MenuCommand::kMvpTracker, windows.mvp_tracker->window.open);
  open_when(MenuCommand::kCardAlbum, windows.card_album->open);
  open_when(MenuCommand::kPetWindow, windows.pet->open);
  open_when(MenuCommand::kRankingBoard, windows.ranking_board->window.open);
  open_when(MenuCommand::kReputation, windows.reputation->window.open);
  open_when(MenuCommand::kAttendance, windows.attendance->window.open);
  open_when(MenuCommand::kMarket, windows.trade->market.state.open);
  open_when(MenuCommand::kDatabase, windows.monster_sheet->database.state.open);
  open_when(MenuCommand::kRojeweled, windows.minigames->rojeweled.open);
  open_when(MenuCommand::kRoggle, windows.minigames->roggle.open);
  open_when(MenuCommand::kSurvivors, windows.minigames->survivors_prepare.open);
  open_when(MenuCommand::kArmory, windows.armory->open);
  open_when(MenuCommand::kBooking, windows.party_booking->window.open);
  open_when(MenuCommand::kCashShop, windows.cash_shop->state.open);
  open_when(MenuCommand::kMail, windows.mail->box.open);
  open_when(MenuCommand::kAchievement, windows.achievements->window.open);
  open_when(MenuCommand::kQuest, windows.quests->window.open);
  open_when(MenuCommand::kParty, windows.party->window.open);
  open_when(MenuCommand::kBattleground,
            windows.battleground->window.open || windows.battleground->window.standby_open);
  const auto lit_when = [&facts](MenuCommand command, bool lit) {
    if (lit) {
      facts.lit.push_back(command);
    }
  };
  // LE COURRIER S'ALLUME : la pastille du serveur, ou un non-lu de la liste.
  lit_when(MenuCommand::kMail, windows.mail->news_lit);
  // LES SUCCÈS S'ALLUMENT à l'achèvement d'un succès, jusqu'à la réouverture.
  lit_when(MenuCommand::kAchievement, windows.achievements->news_lit);
  // LES QUÊTES S'ALLUMENT à l'arrivée d'une quête, jusqu'à la réouverture.
  lit_when(MenuCommand::kQuest, windows.quests->news_lit);
  // LE CARNET S'ALLUME quand un favori entre dans sa fenêtre.
  lit_when(MenuCommand::kMvpTracker, windows.mvp_tracker->badge_lit);
  // LA TÊTE DU STATUT : refaite ici quand elle change, montrée tant qu'elle est
  // rendue. Sans garde-robe, le Statut garde son art.
  if (pieces.status_head->has_value() && pieces.wardrobe->has_value()) {
    (*pieces.status_head)->Refresh(StatusHeadKeyOf(world, styles, character_id));
    facts.status_head = SkinImageOf((*pieces.status_head)->normal());
    facts.status_head_pressed = SkinImageOf((*pieces.status_head)->pressed());
  }
  return facts;
}

void ApplyMenuCommand(MenuCommand command, const MenuIconTargets& to) {
  if (to.windows == nullptr) {
    return;
  }
  const MenuIconOpeners openers = to.windows->menu_icons->look != nullptr
                                      ? OpenersOf(*to.windows->menu_icons->look)
                                      : MenuIconOpeners{};
  if (const std::optional<GameAction> action = ActionOfMenuCommand(command, openers);
      action.has_value()) {
    const KeyPress press{.sheet = &*to.windows->character,
                         .status = &to.windows->status->state,
                         .equip_window = &to.windows->equip_window->state,
                         .pet = &*to.windows->pet,
                         .inventory = &*to.windows->inventory,
                         .party = &to.windows->party->window,
                         .bank = to.bank,
                         .card_album = to.card_album,
                         .card_album_window = &*to.windows->card_album,
                         .armory = to.armory,
                         .armory_window = &*to.windows->armory,
                         .cash_shop = to.cash_shop,
                         .mail = to.mail,
                         .achievements = to.achievements,
                         .quests = to.quests,
                         .craft_atlas = &to.windows->craft_atlas->state,
                         .navigation = &to.windows->navigation->state,
                         .world_map = &to.windows->navigation->world_map,
                         .mvp_tracker = to.mvp_tracker,
                         .link = to.link,
                         .world = to.world,
                         .now_ms = to.now_ms};
    // ⚠ LA CAMÉRA N'EST LUE PAR AUCUNE DE CES ACTIONS : elle ne sert qu'à
    // recadrer la carte entière, qui n'a pas d'icône.
    static_cast<void>(TriggerAction(press, *action, /*repeat=*/false, ro::render::Camera{}));
    return;
  }
  // LES FENÊTRES SANS ACTION DE RACCOURCI : une bascule, comme au clavier.
  switch (command) {
    case MenuCommand::kOption:
      to.windows->options->open = !to.windows->options->open;
      break;
    case MenuCommand::kShortcut:
      to.windows->hotkeys->open = !to.windows->hotkeys->open;
      break;
    case MenuCommand::kBattleground:
      if (to.battleground != nullptr) {
        to.battleground->RequestOpen(to.windows->battleground);
      }
      break;
    case MenuCommand::kRankingBoard:
      ToggleRankingBoard(to.windows->ranking_board);
      break;
    case MenuCommand::kAttendance:
      to.windows->attendance->toggle_asked = true;
      break;
    case MenuCommand::kReputation:
      ToggleReputationWindow(to.windows->reputation);
      break;
    case MenuCommand::kBooking:
      TogglePartyBooking(to.windows->party_booking);
      break;
    case MenuCommand::kMarket:
      to.windows->trade->market.toggle_asked = true;
      break;
    case MenuCommand::kDatabase:
      to.windows->monster_sheet->database.toggle_asked = true;
      break;
    // LES MINI-JEUX : ouverts, ils se ferment ; fermés, ils se demandent par le
    // chemin de la salle, qui ferme celle-ci quand l'accueil de Survivants s'ouvre.
    case MenuCommand::kRojeweled: {
      MinigameWindows& minigames = to.windows->minigames;
      minigames.icon_answer.open_rojeweled = !minigames.rojeweled.open;
      minigames.rojeweled.open = false;
      break;
    }
    case MenuCommand::kRoggle: {
      MinigameWindows& minigames = to.windows->minigames;
      minigames.icon_answer.open_roggle = !minigames.roggle.open;
      minigames.roggle.open = false;
      break;
    }
    case MenuCommand::kSurvivors: {
      MinigameWindows& minigames = to.windows->minigames;
      minigames.icon_answer.open_survivors = !minigames.survivors_prepare.open;
      minigames.survivors_prepare.open = false;
      break;
    }
    default:
      // ⚠ UN CAS PAR DÉFAUT, à rebours du dépôt : les icônes sans fenêtre ne
      // remontent jamais jusqu'ici — la grille ouvre pour elles la fenêtre
      // d'attente. Ce `switch` filtre les sept qui restent.
      break;
  }
}

}  // namespace moonclient
