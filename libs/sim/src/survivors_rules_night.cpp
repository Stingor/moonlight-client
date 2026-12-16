#include "ro/sim/survivors_rules.h"

#include "survivors_shipped.h"

namespace ro::sim::survivors {

namespace {

constexpr std::uint32_t kNightMinuteMs = 60000;

// LA NUIT SANS FIN. La horde est déjà près de son plafond quand elle s'ouvre :
// ce sont les PV et les dégâts qui montent. Le terme au carré finit par passer
// n'importe quel soin et n'importe quel vol de vie. La horde part cinq
// fois plus lente que les héros et finit juste devant le plus rapide : fuir ne
// suffit qu'un temps. La demi-heure n'est qu'une garde, que la montée met hors
// d'atteinte.
constexpr NightRule kNight{.most_ms = 30 * kNightMinuteMs,
                           .hp_pct_per_minute = 15,
                           .hp_pct_per_minute_squared = 4,
                           .hurt_pct_per_minute = 5,
                           .hurt_pct_per_minute_squared = 2,
                           .walk_pct_per_minute_squared = 4,
                           .fastest_units_per_step = 220,
                           .floor_per_minute = 20,
                           .elite_every_ms = 45000,
                           .mini_boss_every_ms = 2 * kNightMinuteMs,
                           .boss_every_ms = 5 * kNightMinuteMs,
                           .boss_hp_pct = 40,
                           .shelter_ms = 3000};

}  // namespace

NightRule ShippedNight() { return kNight; }

}  // namespace ro::sim::survivors
