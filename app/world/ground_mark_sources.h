#pragma once

#include <cstdint>
#include <span>
#include <unordered_map>

#include "ro/render/ground_marks.h"
#include "ro/render/sprite_renderer.h"
#include "ro/sim/ground_memory.h"
#include "ro/sim/ground_skill_log.h"
#include "ro/sim/strike_log.h"
#include "ro/sim/world_fwd.h"

#include "world/map_stage.h"

namespace moonclient {

// D'OÙ VIENNENT LES MARQUES DU SOL : les pas des corps de l'image, les sorts qui
// frappent, ceux qu'on pose sur une case, et les unités qui y brûlent.
class GroundMarkSources {
 public:
  // `snow_lies` : il y a de la neige à marquer ; sans elle, seul un sort de froid
  // laisse quelque chose. `marks` reçoit ce qui vient d'arriver.
  void Notice(const ro::sim::World& world, ro::sim::WalkPlanner& planner, const MapStage& stage,
              std::span<const ro::render::DrawnActor> bodies, bool snow_lies, std::uint32_t now_ms,
              ro::render::GroundMarks& marks);
  // LE PIED DE CHAQUE SORTE DE CORPS, appris sur ceux qui se dessinent ; `ids` va avec
  // `bodies`.
  void LearnFeet(const ro::sim::World& world, std::span<const ro::render::DrawnActor> bodies,
                 std::span<const std::uint32_t> ids);
  // CE QUE LE SERVEUR A RETENU, posé au sol. ⚠ CE QUE LE CLIENT A VU L'EMPORTE : une
  // trace dont `marks` a déjà la pareille au même endroit est sautée.
  void Recall(std::span<const ro::sim::RememberedMark> remembered, const MapStage& stage,
              bool snow_lies, ro::render::GroundMarks& marks) const;
  // ⚠ LES CURSEURS RESTENT : ce que le journal porte d'avant n'a rien à marquer sur
  // la carte suivante.
  void Forget();

 private:
  ro::render::StepTracker steps_;
  ro::sim::StrikeCursor strikes_;
  ro::sim::UnseenGroundSkillCursor unseen_skills_;
  // Le dernier sort posé que chaque acteur a montré, par son instant.
  std::unordered_map<std::uint32_t, std::uint32_t> laid_ms_;
  std::unordered_map<std::uint16_t, ro::render::Foot> feet_;
  // Quand la case d'une unité qui brûle a fondu pour la dernière fois.
  std::unordered_map<std::uint32_t, std::uint32_t> burned_ms_;
};

}  // namespace moonclient
