#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "ro/ui/chat_link.h"
#include "ro/ui/item_link_cell.h"
#include "ro/ui/skin_art.h"
#include "ro/ui/trade_widgets.h"

namespace ro::ui {

// ── L'AFFINAGE PAR PNJ ──────────────────────────────────────────────────────
//
// Un forgeron ouvre cette fenêtre. À gauche le cadre du jeu, au pixel : le fond
// animé, les quatre cases de minerai et la cinquième de la Bénédiction du
// forgeron, la pièce, la chance, les boutons Affiner, Retour et Encore. À droite,
// un volet repliable liste les pièces du sac, chacune avec ce qui l'empêche.
//
// 🔴 LA FENÊTRE NE TIENT RIEN DU JEU : `app` compose tout — l'image du fond, ce
// qui s'allume, les textes —, et elle rend des intentions. Elle ne garde que son
// ouverture, le repli du volet et le menu du clic droit.

inline constexpr const char* kNpcRefineWindowId = "npc_refine";

// Les quatre cases de minerai du cadre ; la bénédiction a la cinquième.
inline constexpr std::size_t kRefineMaterialSlots = 4;

// L'ÉTAT QUE LE CADRE MONTRE.
enum class RefinePhase : std::uint8_t {
  // Aucune pièce.
  kWait,
  // Une pièce, ses minerais.
  kReady,
  // Le marteau frappe : le résultat est connu, il se met en scène.
  kWork,
  kSucceeded,
  kFailed,
  kDowngraded,
  // La pièce est détruite.
  kBroken,
};

// UNE CASE DE MATÉRIAU : minerai ou bénédiction.
struct RefineMaterialView {
  TradeItemView item;
  int owned = 0;
  int needed = 0;
};

// LES IMAGES DU CADRE, résolues par `app`. Une absente garde une taille nulle et
// sa part se dessine sans elle.
struct NpcRefineArt {
  SkinImage background;
  std::array<SkinImage, kRefineMaterialSlots> material_chosen;
  SkinImage blessing_chosen;
  SkinImage notice_icon;
  // Affiner : au repos, enfoncé, éteint.
  std::array<SkinImage, 3> refine_button;
  // Retour et Encore : au repos, enfoncé ; Encore éteint en troisième.
  std::array<SkinImage, 2> back_button;
  std::array<SkinImage, 3> again_button;
  SkinImage grade_badge;
};

// UNE PIÈCE DU SAC, dans le volet.
struct RefinePieceView {
  std::uint16_t client_slot = 0;
  TradeItemView item;
  // Pourquoi elle ne se choisit pas, déjà traduit ; vide si elle le peut.
  std::string_view refusal;
  bool chosen = false;
};

struct NpcRefineView {
  RefinePhase phase = RefinePhase::kWait;
  NpcRefineArt art;

  // ── LE CADRE ──────────────────────────────────────────────────────────────
  // Les minerais offerts, au plus quatre, et celui qui est choisi (-1 : aucun).
  std::span<const RefineMaterialView> materials;
  int chosen_material = -1;
  // La bénédiction : `needed` nul quand le niveau ne la prend pas.
  RefineMaterialView blessing;
  bool blessing_on = false;
  // La pièce posée ; `item_id` nul en attente. Son nom, déjà composé, et sa
  // case du sac, que ses gestes désignent.
  TradeItemView piece;
  std::uint16_t piece_slot = 0;
  // « Succès » et la chance, ou le mot du résultat, déjà écrits.
  std::string_view headline;
  // Vide : pas de pourcentage à droite du titre.
  std::string_view headline_rate;
  // Le nom sous la pièce : le sien, ou « cette pièce est détruite ».
  std::string_view caption;

  // Affiner : montré hors des résultats, allumé quand tout y est, et son prix.
  bool refine_lit = false;
  std::string_view refine_cost;
  // Retour et Encore, montrés après un résultat. Leur aspect suit la réussite.
  bool after_result = false;
  bool success_look = false;
  bool again_lit = false;
  std::string_view again_rate;
  std::string_view again_cost;
  // Les libellés des boutons, déjà traduits.
  std::string_view refine_label;
  std::string_view back_label;
  std::string_view again_label;
  std::string_view cancel_label;
  // Annuler se retient pendant le travail.
  bool cancel_lit = true;

  // La ligne d'avis, déjà écrite, et sa couleur : rouge pour un empêchement.
  std::string_view notice;
  bool notice_warns = false;

  // ── LE VOLET ──────────────────────────────────────────────────────────────
  std::string_view pieces_title;
  std::string_view pieces_empty;
  std::span<const RefinePieceView> pieces;

  // Le rang du choix : une demande le renvoie, et `app` refuse celle dont le
  // choix a changé depuis.
  std::uint32_t choice_seq = 0;
  // Une demande attend sa réponse, ou le marteau frappe : tout se retient.
  bool held = false;
};

// Ce que la fenêtre garde d'une image à l'autre.
struct NpcRefineWindowState {
  // Recopié par `app` depuis le modèle ; la croix, Échap et « Annuler » le
  // baissent — Annuler seulement s'il est allumé.
  bool open = false;
  // Le rang de l'ouverture montrée : une ouverture neuve remet tout à zéro.
  std::uint32_t opening_seen = 0;
  // Le volet des pièces est replié.
  bool pieces_folded = false;
  // Le menu qu'un clic droit sur un item a armé.
  ItemLinkMenu item_menu;
};

struct NpcRefineWindowAction {
  // La croix, Échap ou « Annuler ». ⚠ AUSSI ÉCRITE DANS `state.open`.
  bool close = false;
  // La case du sac à poser ; zéro pour rien.
  std::uint16_t choose_slot = 0;
  // La pièce posée est retirée (double-clic sur elle).
  bool remove_piece = false;
  // Le minerai cliqué, par son rang ; -1 pour rien.
  int pick_material = -1;
  bool toggle_blessing = false;
  // Affiner ou Encore, sur le choix de ce rang.
  bool refine = false;
  bool again = false;
  std::uint32_t choice_seq = 0;
  bool back = false;
  // Ce que la souris survole et ce qu'un geste vise : une case du sac, ou un
  // item désigné par son identifiant (minerai, bénédiction).
  std::uint16_t hovered_slot = 0;
  std::uint32_t hovered_id = 0;
  std::uint16_t describe_slot = 0;
  std::uint32_t describe_id = 0;
  ChatLinkGesture item_gesture = ChatLinkGesture::kDescribe;
};

// Remet la fenêtre à l'état d'une ouverture neuve.
void OpenNpcRefineOn(NpcRefineWindowState& state, std::uint32_t opening_seq);

// Dessine la fenêtre si elle est ouverte.
[[nodiscard]] NpcRefineWindowAction DrawNpcRefineWindow(NpcRefineWindowState& state,
                                                        const NpcRefineView& view,
                                                        const SkinArt& art,
                                                        ItemLinkFacts link_facts = {});

}  // namespace ro::ui
