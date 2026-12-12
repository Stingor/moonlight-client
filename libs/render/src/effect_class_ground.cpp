// LES CLASSES QUI FONT PLEUVOIR DES `.str` AUTOUR D'UN POINT : la secousse de
// Violent Quake et l'éclosion d'All Bloom, posées sur une case, puis les étoiles
// de l'Empereur du ciel — Star Cannon et Twinkling Galaxy sur leur unité, la
// galaxie de Star Burst sur son porteur.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "effect_class_internal.h"

namespace ro::render::effect_class {
namespace {

EffectClassStrHost GroundHost(std::string_view path, glm::vec3 position, bool behind_actors) {
  EffectClassStrHost host;
  host.path = std::string(path);
  host.position = position;
  host.behind_actors = behind_actors;
  return host;
}

// RETIRE LES HÔTES QUI ONT FINI AU TIC D'AVANT, puis fait jouer les autres : un
// hôte qui finit se peint encore une fois, sur sa dernière image.
void AdvanceOrDrop(std::vector<EffectClassStrHost>& hosts, const EffectClassTick& tick) {
  std::erase_if(hosts, [](const EffectClassStrHost& host) { return host.finished; });
  for (EffectClassStrHost& host : hosts) {
    static_cast<void>(AdvanceEffectClassStrHost(host, tick));
  }
}

void DrawAll(const std::vector<EffectClassStrHost>& hosts, EffectClassOutput& output) {
  for (const EffectClassStrHost& host : hosts) {
    DrawEffectClassStrHost(host, output);
  }
}

// ── Violent Quake (1760) et All Bloom (1798) ─────────────────────────────────
//
// UNE SECOUSSE OU UNE ÉCLOSION SUR LA CASE, tirée parmi ses variantes, et son
// bruit à la naissance. L'instance vit tant qu'un de ses fichiers joue.
//
// La secousse est relevée de huit unités DANS LE PLAN DE LA CAMÉRA, recalculé à
// chaque tic ; l'éclosion pose un fond au sol et une bombe par-dessus.
constexpr std::uint32_t kViolentQuake = 1760;
constexpr const char* kQuakePattern = "violentquake\\violentquake\\violentquake_%02d.str";
constexpr std::int32_t kQuakeVariants = 3;
constexpr glm::vec3 kQuakeOffset{0.0F, -8.0F, 0.0F};
constexpr std::string_view kQuakeSound = "effect\\AG_VIOLENT_QUAKE.wav";
constexpr std::array<std::string_view, 2> kBloomBottoms = {
    "allbloom\\allbloom_bomb\\allbloom_bomb01_bottom.str",
    "allbloom\\allbloom_bomb\\allbloom_bomb02_bottom.str"};
constexpr std::array<std::string_view, 2> kBloomBombs = {
    "allbloom\\allbloom_bomb\\allbloom_bomb01.str", "allbloom\\allbloom_bomb\\allbloom_bomb02.str"};
constexpr std::string_view kBloomSound = "effect\\AG_ALL_BLOOM.wav";
constexpr std::size_t kPathCapacity = 128;

class ViolentQuake final : public EffectClassInstance {
 public:
  explicit ViolentQuake(const EffectClassBirth& birth) : EffectClassInstance(birth) {
    if (effect_id_ == kViolentQuake) {
      quake_ = true;
      const std::int32_t variant = std::max(Rand() % kQuakeVariants, 0) + 1;
      std::array<char, kPathCapacity> path{};
      std::snprintf(path.data(), path.size(), kQuakePattern, variant);
      hosts_.push_back(GroundHost(path.data(), position_, false));
      QueueSound(kQuakeSound, 0);
      return;
    }
    const auto variant = static_cast<std::size_t>(
        std::max(Rand() % static_cast<std::int32_t>(kBloomBombs.size()), 0));
    hosts_.push_back(GroundHost(kBloomBottoms[variant], position_, true));
    hosts_.push_back(GroundHost(kBloomBombs[variant], position_, false));
    QueueSound(kBloomSound, 0);
  }
  [[nodiscard]] bool Alive(const EffectClassTick& /*tick*/) const override {
    return !hosts_.empty();
  }
  void Draw(const EffectClassView& /*view*/, EffectClassOutput& output) const override {
    DrawAll(hosts_, output);
  }

 protected:
  void Update(const EffectClassTick& tick, EffectClassOutput& /*output*/) override {
    const glm::vec3 place =
        quake_ ? position_ + CameraPlaneOffset(tick.view, kQuakeOffset) : position_;
    for (EffectClassStrHost& host : hosts_) {
      host.position = place;
    }
    AdvanceOrDrop(hosts_, tick);
  }

 private:
  std::vector<EffectClassStrHost> hosts_;
  bool quake_ = false;
};

// ── Twinkling Galaxy (2349) et Star Cannon (2350) ────────────────────────────
//
// UNE PAIRE D'ÉTOILES tous les dix-huit tics tant que l'unité est là, en un
// point du carré autour d'elle, quinze unités plus haut, l'étendue réglée par
// le niveau ; chaque paire sonne au tic d'après. L'instance survit à l'unité le
// temps que ses dernières étoiles finissent.
//
// ⚠ AU NIVEAU ZÉRO, l'étendue se lit hors de sa table : rien ne naît ici.
constexpr std::uint32_t kStarCannon = 2350;
constexpr std::string_view kStarSound = "effect\\SKY_EMPEROR\\ske_star_cannon.wav";
constexpr std::string_view kCannonBottom =
    "SKY_EMPEROR\\SKE_STAR_CANNON\\star_cannon_bottom\\ske_star_cannon_bottom.str";
constexpr std::string_view kCannonMain =
    "SKY_EMPEROR\\SKE_STAR_CANNON\\star_cannon\\ske_star_cannon.str";
constexpr std::string_view kGalaxyBottom =
    "SKY_EMPEROR\\SKE_TWINKLING_GALAXY\\twinkling_galaxy_bottom\\ske_twinkling_galaxy_bottom.str";
constexpr std::string_view kGalaxyStar =
    "SKY_EMPEROR\\SKE_TWINKLING_GALAXY\\twinkling_galaxy\\ske_twinkling_galaxy03.str";
constexpr std::int32_t kStarPeriodTicks = 18;
constexpr std::array<std::int32_t, 5> kStarSpans = {13, 13, 11, 11, 9};
constexpr std::int32_t kStarSpanUnit = 50;
constexpr float kStarSpread = 0.1F;
constexpr float kHalfSpan = 0.5F;
constexpr float kStarLift = -15.0F;

class StarRain final : public EffectClassInstance {
 public:
  explicit StarRain(const EffectClassBirth& birth) : EffectClassInstance(birth) {
    level_index_ =
        std::min(static_cast<std::uint32_t>(level_), static_cast<std::uint32_t>(kStarSpans.size()));
    const bool cannon = effect_id_ == kStarCannon;
    bottom_ = cannon ? kCannonBottom : kGalaxyBottom;
    star_ = cannon ? kCannonMain : kGalaxyStar;
  }
  [[nodiscard]] bool Alive(const EffectClassTick& tick) const override {
    return tick.owner_present || !stars_.empty();
  }
  void Draw(const EffectClassView& /*view*/, EffectClassOutput& output) const override {
    DrawAll(stars_, output);
  }

 protected:
  void Update(const EffectClassTick& tick, EffectClassOutput& /*output*/) override {
    if (tick.owner_present && level_index_ > 0 && ticks_ % kStarPeriodTicks == 0) {
      const std::int32_t span = kStarSpanUnit * kStarSpans[level_index_ - 1];
      const float half = static_cast<float>(span) * kHalfSpan;
      glm::vec3 place = position_ + glm::vec3{0.0F, kStarLift, 0.0F};
      place.x += (static_cast<float>(std::max(Rand() % (span + 1), 0)) - half) * kStarSpread;
      place.z += (static_cast<float>(std::max(Rand() % (span + 1), 0)) - half) * kStarSpread;
      stars_.push_back(GroundHost(bottom_, place, true));
      stars_.push_back(GroundHost(star_, place, false));
      QueueSound(kStarSound, age_ + 1);
    }
    AdvanceOrDrop(stars_, tick);
    ++ticks_;
  }

 private:
  std::vector<EffectClassStrHost> stars_;
  std::string_view bottom_;
  std::string_view star_;
  std::uint32_t level_index_ = 0;
  std::int32_t ticks_ = 0;
};

// ── La galaxie de Star Burst (2348) ──────────────────────────────────────────
//
// SUR SON PORTEUR, tant que l'état dure : tous les quinze tics, une paire
// d'étoiles — la quatrième image d'un cycle de quatre —, qui suit le porteur
// relevée dans le plan de la caméra, et qui sonne au tic d'après. Une seconde
// naissance sur le même porteur reprend celle-ci.
constexpr const char* kBurstPattern =
    "SKY_EMPEROR\\SKE_TWINKLING_GALAXY\\twinkling_galaxy\\ske_twinkling_galaxy%02d.str";
constexpr std::int32_t kBurstPeriodTicks = 15;
constexpr std::int32_t kBurstCycle = 4;
constexpr glm::vec3 kBurstOffset{0.2F, -13.5F, 0.0F};

class StarBurstGalaxy final : public EffectClassInstance {
 public:
  explicit StarBurstGalaxy(const EffectClassBirth& birth) : EffectClassInstance(birth) {
    reused_on_same_owner_ = true;
  }
  [[nodiscard]] bool Alive(const EffectClassTick& tick) const override {
    return tick.owner_present || !stars_.empty();
  }
  void Draw(const EffectClassView& /*view*/, EffectClassOutput& output) const override {
    DrawAll(stars_, output);
  }

 protected:
  void Update(const EffectClassTick& tick, EffectClassOutput& /*output*/) override {
    if (tick.owner_present && ticks_ % kBurstPeriodTicks == 0) {
      std::array<char, kPathCapacity> path{};
      std::snprintf(path.data(), path.size(), kBurstPattern,
                    ticks_ / kBurstPeriodTicks % kBurstCycle);
      stars_.push_back(GroundHost(kGalaxyBottom, position_, true));
      stars_.push_back(GroundHost(path.data(), position_, false));
      QueueSound(kStarSound, age_ + 1);
    }
    std::erase_if(stars_, [](const EffectClassStrHost& host) { return host.finished; });
    const glm::vec3 lifted = position_ + CameraPlaneOffset(tick.view, kBurstOffset);
    for (EffectClassStrHost& star : stars_) {
      star.position = lifted;
      static_cast<void>(AdvanceEffectClassStrHost(star, tick));
    }
    ++ticks_;
  }

 private:
  std::vector<EffectClassStrHost> stars_;
  std::int32_t ticks_ = 0;
};

}  // namespace

std::unique_ptr<EffectClassInstance> MakeViolentQuake(const EffectClassBirth& birth,
                                                      const EffectClassView& /*view*/) {
  return std::make_unique<ViolentQuake>(birth);
}

std::unique_ptr<EffectClassInstance> MakeStarRain(const EffectClassBirth& birth,
                                                  const EffectClassView& /*view*/) {
  return std::make_unique<StarRain>(birth);
}

std::unique_ptr<EffectClassInstance> MakeStarBurstGalaxy(const EffectClassBirth& birth,
                                                         const EffectClassView& /*view*/) {
  return std::make_unique<StarBurstGalaxy>(birth);
}

}  // namespace ro::render::effect_class
