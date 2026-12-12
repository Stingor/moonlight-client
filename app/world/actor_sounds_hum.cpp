// LES BOURDONS : un bruit qu'un effet rejoue à période fixe tant qu'il vit.
// Voir `ActorSounds::HummingEffect`.

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>

#include "ro/render/effect_duration.h"
#include "ro/render/effect_frame.h"
#include "ro/render/effect_sound_table.h"
#include "ro/render/str_effect_setup.h"

#include "world/actor_sounds.h"

namespace moonclient {

void ActorSounds::Hum(const LaunchedEffect& effect, const ro::render::EffectSoundEntry& entry,
                      std::uint32_t now_ms) {
  // ⚠ L'ÉCHÉANCE EST LA VIE DE L'EFFET, pas celle de l'unité — nous ne savons
  // rien d'elle ici. Et c'est suffisant : une unité au sol resème son effet plus
  // souvent qu'il ne dure, donc chaque semis repousse l'échéance et le silence
  // tombe peu après le dernier. Une durée inconnue rend ZÉRO, et un bourdon qui
  // expire à l'instant où il naît ne sonne pas : l'essai tient l'invariant
  // qu'aucun bruit périodique n'est dans ce cas.
  //
  // 🔴 SAUF POUR UN FICHIER QUI BOUCLE TANT QUE SON PORTEUR EST LÀ : semé une
  // seule fois, il n'est jamais resemé, et sa durée de table ne dit rien de la
  // vie de l'unité. Le sol d'Abyss Square sonne ainsi jusqu'au départ de
  // l'unité, ni avant ni après. Voir `HummingEffect::lives_with_id`.
  const ro::render::StrEffectSetup* const setup = ro::render::StrEffectSetupFor(effect.effect_id);
  const std::uint32_t lives_with_id =
      setup != nullptr && setup->loops && setup->lives_with_owner ? effect.bearer_id : 0U;
  const std::int32_t life_ticks = ro::render::EffectDurationTicks(effect.effect_id);
  if (life_ticks <= 0 && lives_with_id == 0) {
    return;
  }
  const auto to_ms = [](std::int32_t ticks) {
    return static_cast<std::uint32_t>(ticks) *
           static_cast<std::uint32_t>(ro::render::kEffectTickMs);
  };
  const std::uint32_t until_ms =
      lives_with_id != 0 ? std::numeric_limits<std::uint32_t>::max() : now_ms + to_ms(life_ticks);
  const auto same = [&effect, &entry](const HummingEffect& hum) {
    return hum.effect_id == effect.effect_id && hum.ground == effect.ground &&
           hum.sound == entry.sound;
  };
  if (const auto found = std::ranges::find_if(humming_, same); found != humming_.end()) {
    // ⚠ ON NE REMET PAS L'ÉCHÉANCE DU PROCHAIN COUP. Le client fait naître une
    // instance neuve qui carillonne depuis son propre tic zéro, mais les deux se
    // chevauchent : recaler à chaque semis ferait battre le bourdon au rythme de
    // la RELANCE, treize fois trop lent, et c'est exactement le défaut qu'on
    // corrige.
    found->until_ms = until_ms;
    return;
  }
  humming_.push_back({effect.effect_id, std::string(entry.sound), effect.ground,
                      to_ms(entry.period_ticks), now_ms + to_ms(entry.delay_ticks), until_ms,
                      lives_with_id});
}

}  // namespace moonclient
