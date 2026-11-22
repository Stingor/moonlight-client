// LA FICHE D'UN MONSTRE, vue de la boucle : ce que la fenêtre a rendu à
// l'image précédente, le relevé de Sense qui l'ouvre, ce qu'il faut demander au
// serveur, puis la vue qu'elle dessinera.
//
// ⚠ À CÔTÉ DE LA BOUCLE : la fenêtre forme un sujet entier — une fiche reçue,
// ses gestes, son sprite qui réagit et qui parle.

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "ro/core/log.h"
#include "ro/formats/navi_tables.h"
#include "ro/net/monster_sheet.h"
#include "ro/render/skill_sound_table.h"
#include "ro/sim/bank.h"
#include "ro/sim/card_composition.h"
#include "ro/sim/inventory.h"

#include "character/staff_view.h"
#include "chat/chat_view.h"
#include "game/bug_report_context.h"
#include "game/game.h"
#include "game/map_plan_tip.h"
#include "game/navigation_windows.h"
#include "game/ui_window_rounds.h"
#include "options/monster_sheet_options.h"

namespace moonclient {
namespace {

// Le volume d'un son de la fiche : plein, et au centre — il ne vient d'aucun
// point du monde.
constexpr float kSheetSoundGain = 1.0F;
constexpr float kSheetSoundPan = 0.0F;

// La navigation connaît-elle une apparition de cette classe sur la carte ?
[[nodiscard]] bool HuntsOn(const ro::formats::NaviData* data, std::string_view map,
                           std::uint32_t sprite_class) {
  if (data == nullptr || sprite_class == 0) return false;
  const ro::formats::NaviMapIndex index = data->FindMap(map);
  if (index == ro::formats::kNoNaviMap) return false;
  return std::ranges::any_of(data->SpawnsOn(index), [&](std::uint32_t rank) {
    return data->spawns[rank].sprite_class == sprite_class;
  });
}

}  // namespace

// LES GESTES D'UNE CARTE dans une table : la guider, poser son lien, son
// survol, ou une entrée de son menu, celui de tout lien de lieu. `guide` est
// la carte à guider, que l'appelant a pu déjà servir autrement. Vide : pas de
// geste.
void Game::FollowMapGestures(std::string_view guide, const ro::ui::MapLinkAsk& asked,
                             std::uint32_t now_ms) {
  if (!guide.empty()) {
    navi_.GuideToPlace(std::string(guide), 0, 0);
  }
  if (!asked.link_map.empty()) {
    PostChatLink(PlaceLink{.map = asked.link_map});
  }
  if (!asked.hovered_map.empty()) {
    windows_.navigation->place_tip = PlaceTipOf(PlaceLink{.map = asked.hovered_map}, pieces_);
  }
  if (asked.menu_gesture != ro::ui::ChatLinkGesture::kNothing && !asked.menu_map.empty()) {
    FollowPlaceGesture(asked.menu_gesture, PlaceLink{.map = asked.menu_map}, now_ms);
  }
}

void Game::AdvanceMonsterSheet(std::uint32_t now_ms) {
  // LA BASE DE DONNÉES D'ABORD : elle peut héberger la fiche, et les gestes
  // qu'on y a faits sur elle sont ceux de cette image.
  AdvanceDatabase(now_ms);
  if (!monster_sheet_.has_value()) {
    windows_.monster_sheet->view = nullptr;
    return;
  }
  MonsterSheet& sheet = *monster_sheet_;
  ro::ui::MonsterSheetWindowState& state = windows_.monster_sheet->state;
  const ro::ui::MonsterSheetAnswer answer = std::exchange(windows_.monster_sheet->answer, {});
  const MonsterSheetOptions& options = settings_->options().monster_sheet();

  // « SIGNALER UN BUG », de la fenêtre comme de la base : le formulaire de tout
  // rapport, pré-rempli du monstre que l'image a montré. ⚠ AVANT TOUT CE QUI
  // CHANGE LA FICHE MONTRÉE : changement de carte, Sense, homonyme.
  if (answer.report_bug && sheet.shown_id() != 0) {
    const ro::ui::MonsterSheetView& shown = sheet.view();
    AskBugReport(windows_.bug_report, MonsterBugReport(MonsterBugScene{
                                          .monster_id = sheet.shown_id(),
                                          .by_sprite_class = sheet.shown_by_view(),
                                          .name = shown.name,
                                          .aegis_name = shown.aegis_name,
                                          .boss_rank = shown.boss_rank,
                                          .seen_map = sheet.seen_map(),
                                      }));
  }

  // 🔴 UNE AUTRE CARTE, UNE FICHE REFERMÉE ET OUBLIÉE : les ressources du
  // sprite ont pu partir, et une fiche d'une autre session ne s'affiche pas.
  if (sheet.ForgetOnMapEntry(world_.map_entries())) {
    state.open = false;
  }

  // ── UN RELEVÉ DE SENSE L'OUVRE ────────────────────────────────────────────
  //
  // 🔴 L'IDENTIFIANT EST UNE CLASSE DE SPRITE : le paquet ne porte que
  // l'apparence du monstre visé, et c'est le serveur qui remonte à la base.
  if (const std::optional<std::uint32_t> sensed = sheet.TakeSense(options.show_guardians());
      sensed.has_value()) {
    sheet.Open(state, *sensed, /*by_view=*/true);
    sheet.NoteSeenOn(world_.map_name());
  }

  // ── CE QUE LA FENÊTRE A DEMANDÉ ───────────────────────────────────────────
  if (answer.poked) {
    if (MonsterSprite* const sprite = sheet.sprite(); sprite != nullptr) {
      sprite->Poke(state.sprite_direction, now_ms);
    }
  }
  if (answer.open_monster != 0) {
    sheet.Open(state, answer.open_monster, /*by_view=*/false);
  }
  if (answer.open_database && sheet.shown_id() != 0) {
    database_.AskOpen(
        ro::ui::DatabaseTarget{.kind = ro::ui::DatabaseKind::kMonster, .id = sheet.shown_id()});
  }
  ro::ui::AskSkillDescription(windows_.skill_description, answer.describe_skill);
  // ── UNE CARTE D'APPARITION, avec les gestes de tout lieu ──────────────────
  //
  // Le clic CHASSE le monstre sur cette carte — ses zones fixes, puis le plus
  // proche en vue — quand la navigation l'y connaît sous la classe de la
  // fiche ; sinon il guide vers la carte entière. Le Maj+clic pose le
  // `<NAVIL>` de la carte dans la saisie, et le survol emprunte l'infobulle
  // d'un lien de lieu : nom lisible et plan. Le clic droit ouvre le menu de
  // tout lien de lieu, dont « Y aller » vaut le clic.
  std::string_view guide_map = answer.map.guide_map;
  if (!guide_map.empty() && HuntsOn(navi_.data(), guide_map, sheet.shown_id())) {
    navi_.GuideToMonster(guide_map, sheet.shown_id());
    guide_map = {};
  }
  FollowMapGestures(guide_map, answer.map, now_ms);

  // ── LE `@monster` DU STAFF : le monstre montré, autour du personnage ─────
  if (answer.staff_spawn_amount > 0) {
    SendStaffMonster(sheet.CommandName(), answer.staff_spawn_amount, Rights(), link_, world_);
  }

  // ── LES GESTES SUR UN BUTIN, les mêmes que partout où un objet se montre ──
  //
  // ⚠ UN BUTIN EST UN OBJET DE CATALOGUE : ni raffinement, ni cartes. Il se
  // décrit, se relaie et s'interroge par son seul identifiant.
  FollowCatalogItem(answer.item, now_ms);

  // ── POSER LE MONSTRE DANS LA BARRE DE CHAT ────────────────────────────────
  //
  // 🔴 C'EST ICI QUE LE NOM EXISTE : le lien emporte celui que la fiche montre,
  // et le rang qu'elle connaît.
  if (answer.post_link) {
    if (const ro::sim::MonsterSheet* const shown = sheet.shown(); shown != nullptr) {
      PostChatLink(MonsterLink{
          .monster_id = sheet.shown_id(), .rank = shown->boss_rank, .name = shown->name});
    }
  }

  // L'APERÇU D'UN LIEN SURVOLÉ, que les surfaces ont noté à l'image précédente.
  windows_.monster_sheet->preview =
      sheet.Preview(windows_.monster_sheet->preview_state, options.animate(), now_ms);

  // ── LA DEMANDE AU SERVEUR ─────────────────────────────────────────────────
  //
  // ⚠ LA FENÊTRE SEULEMENT OUVERTE : c'est l'ouverture qui pose la question, et
  // une fiche qu'on ne regarde pas n'a pas à se rafraîchir. L'aperçu, lui,
  // demande ce qu'il survole.
  // ── LA BASE DE DONNÉES L'HÉBERGE, quand elle est ouverte ──────────────────
  const bool hosted = HostMonsterSheet(sheet);
  if (link_.is_open()) {
    if (const std::optional<MonsterSheet::Ask> ask =
            sheet.NextAsk(world_.player_status(), state.open || hosted, now_ms);
        ask.has_value()) {
      ReportRefusal(ro::net::RequestMonsterSheet(link_, ask->monster_id, ask->by_view));
    }
  }

  if (!state.open && !hosted) {
    windows_.monster_sheet->view = nullptr;
    database_.NoteMonsterView(windows_.monster_sheet->database, nullptr);
    return;
  }
  const ro::ui::MonsterSheetView& view =
      sheet.Refresh(state, world_.player_status(), options.animate(), true, now_ms);
  sheet.NoteLinkFacts(ItemLinkFactsNow());
  // « Base de données » dans la fiche seule, que la base reprendrait.
  sheet.NoteDatabaseLink(state.open && !sheet.shown_by_view());
  sheet.NoteStaffTools(Rights().staff_tools);
  windows_.monster_sheet->view = state.open ? &view : nullptr;
  database_.NoteMonsterView(windows_.monster_sheet->database, hosted ? &view : nullptr);

  // ── CE QUE LE SPRITE FAIT ENTENDRE ────────────────────────────────────────
  if (MonsterSprite* const sprite = sheet.sprite(); sprite != nullptr) {
    for (const std::string& name : sprite->TakeSounds()) {
      if (!audio_.sound_audible()) {
        continue;
      }
      if (!audio_.KnowsSound(name)) {
        auto bytes = vfs_->Read(std::string(ro::render::kSoundFolder) + name);
        if (!bytes) {
          ro::core::LogWarning("son : {} absent", name);
          continue;
        }
        if (auto held = audio_.LoadSound(name, *bytes); !held) {
          ro::core::LogWarning("son : {} illisible — {}", name, ro::core::Describe(held.error()));
          continue;
        }
      }
      audio_.PlaySound(name, kSheetSoundGain, kSheetSoundPan, ro::audio::SoundChannel::kSprites);
    }
  }
}

}  // namespace moonclient
