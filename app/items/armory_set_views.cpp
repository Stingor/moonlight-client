#include "items/armory_set_views.h"

#include <algorithm>
#include <utility>

#include "ro/render/shown_job.h"

namespace moonclient {

ro::ui::ArmoryLayer ArmoryLayerOf(ro::sim::ArmorySetLayer layer) noexcept {
  return layer == ro::sim::ArmorySetLayer::kCostume ? ro::ui::ArmoryLayer::kCostume
                                                    : ro::ui::ArmoryLayer::kGeneral;
}

ro::sim::ArmorySetLayer ArmorySetLayerOf(ro::ui::ArmoryLayer layer) noexcept {
  return layer == ro::ui::ArmoryLayer::kCostume ? ro::sim::ArmorySetLayer::kCostume
                                                : ro::sim::ArmorySetLayer::kGeneral;
}

bool ArmorySetWearableHere(const ro::sim::ArmorySet& set, const ro::sim::Armory& armory) {
  for (const ro::sim::ArmorySetPlace& place : set.places) {
    const ro::sim::ArmoryPiece* const piece = armory.Find(place.piece_no);
    if (piece != nullptr && piece->item.identified && !piece->wearable_here) {
      return false;
    }
  }
  return true;
}

std::optional<std::uint16_t> ArmoryCharacterJob(std::uint16_t shown_job) noexcept {
  if (ro::render::IsCostumeJob(shown_job)) {
    return std::nullopt;
  }
  return static_cast<std::uint16_t>(ro::render::FootJobOf(shown_job));
}

bool ArmorySetViews::Refresh(const ro::sim::Armory& armory, const ro::vfs::JobNames* jobs,
                             std::span<const std::uint16_t> awaited,
                             std::optional<std::uint16_t> character_job) {
  Sources now{.lists = armory.revision(),
              .orders = armory.orders_revision(),
              .jobs = jobs,
              .awaited = {awaited.begin(), awaited.end()},
              .character_job = character_job};
  if (composed_ && now == sources_) {
    return false;
  }
  sources_ = std::move(now);
  composed_ = true;
  ++revision_;

  const std::span<const ro::sim::ArmorySet> sets = armory.sets();
  views_.assign(sets.size(), ro::ui::ArmorySetView{});
  names_.clear();
  jobs_.clear();
  places_.clear();

  // PREMIER PASSAGE : les textes et les places, et les rangs où chaque set
  // prend les siennes.
  std::vector<std::size_t> place_starts(sets.size() + 1, 0);
  for (std::size_t rank = 0; rank < sets.size(); ++rank) {
    const ro::sim::ArmorySet& set = sets[rank];
    names_.push_back(set.name);
    const std::string_view job_name = set.job == ro::sim::kArmoryNoJob || jobs == nullptr
                                          ? std::string_view()
                                          : jobs->Find(set.job);
    jobs_.emplace_back(job_name);
    place_starts[rank] = places_.size();
    for (const ro::sim::ArmorySetPlace& place : set.places) {
      places_.push_back(ro::ui::ArmorySetPlaceView{
          .layer = ArmoryLayerOf(place.layer), .place = place.place, .piece_no = place.piece_no});
    }
  }
  place_starts[sets.size()] = places_.size();

  // SECOND PASSAGE : les vues, sur ce qui ne bougera plus.
  const std::span<const ro::ui::ArmorySetPlaceView> places = places_;
  for (std::size_t rank = 0; rank < sets.size(); ++rank) {
    const ro::sim::ArmorySet& set = sets[rank];
    ro::ui::ArmorySetView& view = views_[rank];
    view.set_no = set.set_no;
    view.name = names_[rank];
    view.kind = ArmoryLayerOf(set.kind);
    view.order = set.order;
    view.color = set.color;
    view.locked = set.locked;
    view.job = jobs_[rank];
    view.job_here =
        set.job == ro::sim::kArmoryNoJob || !character_job.has_value() || set.job == *character_job;
    view.places = places.subspan(place_starts[rank], place_starts[rank + 1] - place_starts[rank]);
    view.wearable_here = ArmorySetWearableHere(set, armory);
    view.pending =
        armory.SetPending(set.set_no) || std::ranges::binary_search(sources_.awaited, set.set_no);
  }
  return true;
}

void ArmorySetViews::Dress(const ArmoryMannequins& mannequins, const ArmoryLookEffects& effects,
                           const ro::sim::Armory& armory,
                           const ro::sim::HatEffectItems* hat_effects) {
  for (ro::ui::ArmorySetView& view : views_) {
    view.mannequin = mannequins.ImageOf(view.set_no);
    const ro::sim::ArmorySet* const set = armory.FindSet(view.set_no);
    view.has_effect = set != nullptr && !ArmorySetEffects(*set, armory, hat_effects).empty();
    view.effect = view.has_effect ? effects.OverlayOf(view.set_no) : ro::ui::DollOverlay{};
  }
}

}  // namespace moonclient
