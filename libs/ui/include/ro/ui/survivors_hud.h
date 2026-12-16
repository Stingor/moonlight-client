#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include <imgui.h>

#include "ro/core/decimal_text.h"
#include "ro/ui/survivors_effects.h"
#include "ro/ui/survivors_minimap.h"

namespace ro::ui {

// LE HUD D'UNE PARTIE DE « SURVIVANTS DE MIDGARD » (U12, U13), peint sur la
// liste de fond d'ImGui : sous toutes les fenêtres, par-dessus la scène.
//
//   - en haut, la barre d'expérience sur toute la largeur, le niveau dessus ;
//   - le minuteur centré dessous, puis la barre du boss quand il vit ;
//   - en haut à gauche les skills, puis les cartes (icône et niveau) ;
//   - en haut à droite les tués, les Zeny et le compteur discret des messages
//     privés reçus pendant la partie (U5), puis les charges et les vies, la
//     minimap quand elle se montre (`survivors_minimap.h`), puis la colonne
//     des effets en cours ;
//   - sous le minuteur, le temps tenu dans la Nuit, en or, puis la marque « Classée », « Défi » ou
//   « Cursed Water n » ;
//   - en bas à droite, l'illustration de la carte ramassée, qui glisse ;
//   - des flèches au bord de l'écran vers le boss, le boss de passage (en or)
//     et les Old Blue Box hors du champ, et l'annonce du boss de passage ;
//   - la jauge verte de RO sous les pieds du héros, et au-dessus de lui l'avis
//     d'un objet ramassé.
//
// 🔴 IL NE PREND AUCUNE ENTRÉE et ne rend rien : il ne prend ni le clavier ni la
// souris. Il lit seulement où est le curseur, pour l'infobulle d'une case, qui ne
// se saisit pas : marcher vers le curseur continue dessous. La vue porte des
// identifiants de texture, jamais un chemin ; les noms arrivent déjà résolus par `app`.

// Une case de skill ou de carte. `active` : la posture de ce skill dure, et sa
// case se cerne d'or.
struct SurvivorsHudSlot {
  ImTextureID icon = 0;  // 0 : pas d'icône, la case garde sa place
  int level = 0;
  bool active = false;
  // Ce que dit son infobulle. Le nom est déjà résolu ; la description, ⚠ EN FRANÇAIS,
  // marquée par `TrText`, se traduit au dessin.
  const char* name = "";
  const char* description = "";
};

// La case de la rangée partie de `corner` sous le point `mouse_px` ; nulle hors des cases.
[[nodiscard]] const SurvivorsHudSlot* SurvivorsSlotAt(std::span<const SurvivorsHudSlot> slots,
                                                      ImVec2 corner, ImVec2 mouse_px) noexcept;

// Une charge de la Kafra (U12) : l'icône de l'objet RO et les charges qui
// restent dans la partie.
struct SurvivorsHudCharge {
  ImTextureID icon = 0;
  int count = 0;
};

// La carte qui vient d'être ramassée (Q6) : son illustration, à sa taille de
// texture, et où elle en est de sa vignette, de 0 à 1. Sans illustration,
// rien ne paraît.
struct SurvivorsHudCard {
  ImTextureID illustration = 0;
  ImVec2 size;
  float fraction = 0.0F;
};

// kTreasure : un boss de passage, qui s'en va s'il n'est pas tué.
enum class SurvivorsEdgeKind : std::uint8_t { kBoss, kChest, kMeeting, kTreasure };

// Une cible désignée par une flèche de bord quand elle sort du champ, à sa
// place projetée sur l'écran (hors du cadre, ou dedans : rien n'est alors
// peint).
struct SurvivorsEdgeTarget {
  ImVec2 screen_px;
  SurvivorsEdgeKind kind = SurvivorsEdgeKind::kChest;
  // L'icône posée en retrait de la flèche ; 0 : la flèche seule.
  ImTextureID icon = 0;
};

// UN ALLIÉ, au HUD d'une partie coop.
struct SurvivorsHudAlly {
  const char* name = "";
  // Sa classe, déjà traduite, à droite de son nom ; "" : rien à distinguer.
  const char* class_name = "";
  float fill = 1.0F;
  bool down = false;
  std::optional<ImVec2> feet_px;
};

struct SurvivorsHudView {
  int level = 1;
  float exp_fill = 0.0F;  // de 0 à 1, vers le niveau suivant
  std::uint64_t clock_ms = 0;
  // Le temps tenu dans la Nuit sans fin, sous le minuteur ; rien hors d'elle.
  std::optional<std::uint64_t> night_ms;
  std::uint32_t kills = 0;
  std::uint32_t zeny = 0;
  std::span<const SurvivorsHudSlot> skills;
  std::span<const SurvivorsHudSlot> cards;
  const char* boss_name = nullptr;  // nul : aucun boss en vie
  float boss_fill = 0.0F;
  std::span<const SurvivorsEdgeTarget> edge_targets;
  int unread_whispers = 0;  // 0 : rien n'est dit
  std::optional<ImVec2> hero_feet_px;
  // EN COOP : la jauge sous chaque allié visible, et la liste de l'équipe.
  std::span<const SurvivorsHudAlly> allies;
  float hero_fill = 1.0F;
  // Ce que le HUD doit dire à l'équipe, au centre sous les compteurs. ⚠ EN FRANÇAIS,
  // marqué par `TrText`. Nul : rien.
  const char* team_notice = nullptr;
  // L'annonce d'un boss de passage, DÉJÀ TRADUITE, en or sous celle de l'équipe.
  // Nulle : rien.
  const char* treasure_notice = nullptr;
  // Sous les compteurs, les charges qui restent et les vies ; une charge à
  // zéro garde sa case, des vies à zéro ne montrent rien.
  std::span<const SurvivorsHudCharge> charges;
  int lives = 0;
  ImTextureID life_icon = 0;  // l'icône de Resurrection
  // La marque sous le minuteur : « Classée » pour une partie classée,
  // sinon « Défi », sinon « Cursed Water n » au-delà du rang 0.
  bool ranked = false;
  bool challenge = false;
  int cursed_water = 0;
  // La vignette de la carte ramassée, dans le coin bas droit.
  SurvivorsHudCard found_card;
  // Sous les charges et les vies, la colonne des effets en cours ; au-dessus
  // du héros, les avis des objets ramassés (`survivors_effects.h`).
  std::span<const SurvivorsHudEffect> effects;
  std::span<const SurvivorsHudNotice> notices;
  // Sous les charges et les vies, au-dessus des effets.
  SurvivorsMinimapView minimap;
};

void DrawSurvivorsHud(const SurvivorsHudView& view);

// LA VIGNETTE QUI GLISSE : la part de sa largeur sortie du bord droit, de 0
// (cachée) à 1 (entière), le long de sa vie `fraction`. Elle entre pendant le
// premier dixième, reste, et repart pendant le dernier.
[[nodiscard]] float SurvivorsCardSlide(float fraction) noexcept;

// LE MINUTEUR, « mm:ss » ; au-delà d'une heure, les minutes continuent. Le
// tampon tient le pire cas : deux nombres de 64 bits.
inline constexpr std::size_t kSurvivorsClockTextSize =
    core::kDecimalTextBytes<std::uint64_t> + core::kDecimalTextBytes<std::uint64_t>;
[[nodiscard]] std::array<char, kSurvivorsClockTextSize> SurvivorsClockText(std::uint64_t clock_ms);

// LA PLACE D'UNE FLÈCHE DE BORD : sur le bord du cadre rentré de `inset_px`,
// au point où la droite du centre vers la cible le coupe, et l'angle de cette
// droite (radians, 0 vers la droite, sens horaire de l'écran). Rien quand la
// cible est dans le cadre rentré.
struct EdgeArrowPlace {
  ImVec2 tip;
  float angle_radians = 0.0F;
};
[[nodiscard]] std::optional<EdgeArrowPlace> PlaceEdgeArrow(ImVec2 frame_min, ImVec2 frame_max,
                                                           float inset_px, ImVec2 target);

// UN RECTANGLE DE L'ÉCRAN que couvre une fenêtre : la chatbox, un panneau.
struct SurvivorsHudRect {
  ImVec2 min;
  ImVec2 max;
};
// LA MÊME PLACE, HORS DES FENÊTRES : la flèche recule le long de sa droite
// jusqu'à sortir de chaque rectangle `covered`, gonflé de `clearance_px` pour
// que son icône, dessinée derrière elle, en sorte aussi. Une cible dans le
// cadre mais sous une fenêtre a sa flèche, au bord de la fenêtre.
[[nodiscard]] std::optional<EdgeArrowPlace> PlaceEdgeArrow(
    ImVec2 frame_min, ImVec2 frame_max, float inset_px, ImVec2 target,
    std::span<const SurvivorsHudRect> covered, float clearance_px);

}  // namespace ro::ui
