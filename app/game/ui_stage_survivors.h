#pragma once

#include <optional>
#include <span>

#include "ro/ui/chat_window.h"
#include "ro/ui/damage_meter_window.h"
#include "ro/ui/map_sign_banner.h"
#include "ro/ui/options_window.h"
#include "ro/ui/survivors_album_window.h"
#include "ro/ui/survivors_chest_window.h"
#include "ro/ui/survivors_codex_window.h"
#include "ro/ui/survivors_hud.h"
#include "ro/ui/survivors_night_window.h"
#include "ro/ui/survivors_offer_window.h"
#include "ro/ui/survivors_pause_window.h"
#include "ro/ui/survivors_ranking_window.h"
#include "ro/ui/survivors_records_window.h"
#include "ro/ui/survivors_shop.h"
#include "ro/ui/survivors_summary_window.h"
#include "ro/ui/voice_overlay.h"
#include "ro/ui/zone_capture.h"

#include "chat/chat_tab_view.h"

namespace moonclient {

// LA CONVERSATION ET LA VOIX PAR-DESSUS L'ARÈNE : la fenêtre principale — son
// fil et sa saisie — et le témoin de qui parle. La partie ne coupe pas le
// joueur des autres. Les fenêtres flottantes, les salons et les 1:1 attendent
// le retour au jeu.
struct SurvivorsTalkView {
  ro::ui::ChatWindows* chat = nullptr;
  const ro::ui::ChatLinePreview* preview = nullptr;
  const ChatTabsView* tabs = nullptr;
  std::span<const ro::ui::ChatInputLink> links;
  std::span<const ro::ui::ChatEmotion> emotions;
  std::span<const ro::ui::ChatEmojiGroup> emojis;
  // Le compteur de dégâts, quand l'onglet montré est le sien.
  const ro::ui::DamageMeterView* meter = nullptr;
  ro::ui::VoiceOverlayState* voice = nullptr;
};

// UNE IMAGE D'INTERFACE PENDANT UNE PARTIE DE SURVIVORS : le HUD, la fenêtre
// de l'écran en cours, le bandeau du nom de l'arène, la conversation et le
// témoin de la voix (`SurvivorsTalkView`). Les autres fenêtres du jeu ne se
// dessinent pas — elles ne sont ni fermées ni
// déplacées, et l'image qui suit la partie les redessine telles qu'avant.
//
// ⚠ LES VUES POINTENT DANS CE QU'APP A COMPOSÉ POUR L'IMAGE, et les états des
// fenêtres tiennent d'une image à l'autre : app les possède.
struct SurvivorsFrameView {
  // Le HUD, de l'arrivée au voile de la mort ; nul au bilan.
  const ro::ui::SurvivorsHudView* hud = nullptr;
  const ro::ui::SurvivorsOfferView* offer = nullptr;
  ro::ui::SurvivorsOfferState* offer_state = nullptr;
  const ro::ui::SurvivorsChestView* chest = nullptr;
  const ro::ui::SurvivorsPauseView* pause = nullptr;
  ro::ui::SurvivorsPauseState* pause_state = nullptr;
  const ro::ui::SurvivorsSummaryView* summary = nullptr;
  const ro::ui::SurvivorsNightView* night = nullptr;
  // L'Église ouverte par-dessus l'écran de fin.
  const ro::ui::SurvivorsShopView* church = nullptr;
  ro::ui::SurvivorsShopState* church_state = nullptr;
  // Le bandeau du nom de l'arène pendant la descente.
  const ro::ui::MapSignView* map_sign = nullptr;
  // Le tableau mondial ouvert par-dessus l'écran de fin d'une partie classée.
  const ro::ui::SurvivorsRankingView* ranking = nullptr;
  ro::ui::SurvivorsRankingState* ranking_state = nullptr;
  // LES OPTIONS DU JEU par-dessus la pause : la fenêtre du menu Échap, sur ses
  // pages. Nul quand elles ne s'y montrent pas.
  ro::ui::OptionsWindowState* options_state = nullptr;
  std::span<const ro::ui::OptionSectionView> options;
  // LE CODEX par-dessus la pause, qu'il recouvre : la pause ne se dessine pas
  // tant qu'il est ouvert. L'onglet Cartes dessine l'Album. Nul, fermé.
  const ro::ui::SurvivorsCodexView* codex = nullptr;
  ro::ui::SurvivorsCodexState* codex_state = nullptr;
  const ro::ui::SurvivorsAlbumView* album = nullptr;
  ro::ui::SurvivorsAlbumState* album_state = nullptr;
  // Posée par app après la vue du mode, qui ne la connaît pas.
  SurvivorsTalkView talk;
  // L'ENREGISTREUR DE ZONE, comme en jeu : le tracé, le décompte, le témoin du
  // film et son dernier mot. Posé par app, comme la conversation.
  ro::ui::ZoneCaptureView capture;
};

// CE QUE LES FENÊTRES DE L'IMAGE ONT DEMANDÉ : app en fait l'intention de
// l'image suivante.
struct SurvivorsAsk {
  std::optional<ro::ui::SurvivorsOfferAsk> offer;
  bool chest_proceed = false;
  ro::ui::SurvivorsPauseAsk pause;
  // Ce que les options du jeu ont changé : appliqué tout de suite, par le même
  // chemin que le panneau du jeu.
  ro::ui::OptionsWindowAction options;
  ro::ui::SurvivorsSummaryAsk summary;
  std::optional<bool> night;
  ro::ui::SurvivorsShopAsk church;
  ro::ui::SurvivorsRankingAsk ranking;
  ro::ui::SurvivorsCodexAsk codex;
  // Ce que la fenêtre de conversation a demandé, appliqué comme en jeu.
  std::optional<ro::ui::ChatWindowAction> chat;
  // La zone que le tracé a rendue, ou son annulation.
  ro::ui::ZoneCaptureAsk capture;
};

// LES FENÊTRES DE LA MÉTA (Q1) : l'Église, la Kafra, le Codex et les records,
// que l'accueil ouvre par-dessus lui, dans l'image du jeu. L'Église s'ouvre
// aussi par-dessus l'écran de fin, avec le même état, et le Codex par-dessus
// la pause. Les vues sont composées par le mode, qui lit et vide les réponses.
//
// LE TABLEAU MONDIAL DU CLASSEMENT (Q4) les rejoint : l'accueil l'ouvre par
// « Classement », l'écran de fin d'une partie classée par le sien. Il n'existe
// que service ouvert ; le mode le ferme sinon.
struct SurvivorsMetaWindows {
  ro::ui::SurvivorsShopState church;
  ro::ui::SurvivorsShopView church_view;
  ro::ui::SurvivorsShopAsk church_answer;
  ro::ui::SurvivorsShopState kafra;
  ro::ui::SurvivorsShopView kafra_view;
  ro::ui::SurvivorsShopAsk kafra_answer;
  ro::ui::SurvivorsCodexState codex;
  ro::ui::SurvivorsCodexView codex_view;
  ro::ui::SurvivorsCodexAsk codex_answer;
  // Le sort épinglé en objectif, celui des réglages, que le mode pose à chaque
  // image : le Codex le montre, à l'accueil comme sur la pause.
  std::uint16_t objective_skill_id = 0;
  // L'Album, onglet Cartes du Codex : son curseur et son détail tiennent
  // d'une ouverture à l'autre.
  ro::ui::SurvivorsAlbumState album;
  ro::ui::SurvivorsAlbumView album_view;
  ro::ui::SurvivorsRecordsState records;
  ro::ui::SurvivorsRecordsView records_view;
  ro::ui::SurvivorsRankingState ranking;
  ro::ui::SurvivorsRankingView ranking_view;
  ro::ui::SurvivorsRankingAsk ranking_answer;

  // Toutes fermées : une partie commence, ou l'accueil s'est fermé.
  void CloseAll() noexcept {
    church.open = false;
    church.confirming_refund = false;
    kafra.open = false;
    kafra.confirming_refund = false;
    codex.open = false;
    records.open = false;
    ranking.open = false;
  }
  // Échap par-dessus l'écran de fin : la fenêtre du dessus se ferme, le
  // tableau mondial avant l'Église.
  void CloseTopOverSummary() noexcept {
    if (ranking.open) {
      ranking.open = false;
      return;
    }
    church.open = false;
  }
};

}  // namespace moonclient
