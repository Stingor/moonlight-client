// LE .IMF D'UN JOUEUR : le fichier qui dit, image par image, si sa tête passe
// derrière son corps.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "ro/core/sorted_table.h"
#include "ro/render/sprite_catalog.h"

#include "client_tables.h"
#include "sprite_catalog_internal.h"

namespace ro::render {
namespace {

using catalog_internal::BodyClass;
using catalog_internal::BodyJob;
using catalog_internal::Join;
using catalog_internal::SexToken;
using catalog_internal::WearsGmOutfit;

constexpr std::string_view kImfFolder = "data\\imf\\";
constexpr std::string_view kImfExtension = ".imf";

// Les métiers de quatrième classe, du Sky Emperor au dernier : les seuls dont
// la monture cash-shop change aussi le .imf. Les autres gardent celui de leur
// corps à pied.
constexpr std::uint32_t kFirstFourthJob = 4302;
constexpr std::uint32_t kLastFourthJob = 4329;

std::string_view PlayerImfName(std::uint32_t job) {
  const client_tables::PlayerBodyName* found =
      core::RowWithKey(client_tables::kPlayerImfNames, job, &client_tables::PlayerBodyName::job);
  return found == nullptr ? client_tables::kDefaultPlayerBodyName : found->name;
}

}  // namespace

std::optional<std::string> BodyImfPath(const ActorLook& look) {
  // L'habit du GM n'est le corps d'aucun métier : ses images ne suivent
  // aucun .imf.
  if (!look.player || look.item || look.accessory != AccessoryKind::kNone || WearsGmOutfit(look)) {
    return std::nullopt;
  }
  const bool mounted_imf =
      look.cash_mount && look.job >= kFirstFourthJob && look.job <= kLastFourthJob;
  const std::uint32_t job = mounted_imf ? BodyJob(look) : BodyClass(look);
  return Join({kImfFolder, PlayerImfName(job), "_", SexToken(look.sex), kImfExtension});
}

}  // namespace ro::render
