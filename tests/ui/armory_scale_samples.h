#pragma once

// LES COSTUMES ET LE JOURNAL D'ESSAI de l'armurerie, que l'essai d'échelle et
// le banc de ses captures montrent tous deux.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "ro/ui/armory_journal.h"
#include "ro/ui/armory_look_model.h"

#include "armory_samples.h"

namespace ro::test_support {

// LA COLLECTION DES COSTUMES : des noms de longueurs diverses, un look sur
// trois acquis, et deux paliers, dont un qui donne un titre.
struct ArmoryLookSample {
  static constexpr int kLookCount = 40;
  static constexpr int kFirstLookItem = 19000;
  static constexpr int kAcquiredEvery = 3;
  static constexpr int kFirstTier = 10;
  static constexpr int kSecondTier = 30;

  ArmoryLookSample() {
    for (int rank = 0; rank < kLookCount; ++rank) {
      std::array<char, 64> name = {};
      std::snprintf(name.data(), name.size(),
                    rank % kAcquiredEvery == 0 ? "Look %d" : "Look au nom long %04d", rank);
      names.emplace_back(name.data());
    }
    for (int rank = 0; rank < kLookCount; ++rank) {
      ro::ui::ArmoryLookView look;
      look.item_id = static_cast<std::uint32_t>(kFirstLookItem + rank);
      look.name = names[static_cast<std::size_t>(rank)];
      look.acquired = rank % kAcquiredEvery == 0;
      looks.push_back(look);
    }
    tiers.push_back(ro::ui::ArmoryLookTierView{.threshold = kFirstTier, .name = "Premier palier"});
    tiers.push_back(ro::ui::ArmoryLookTierView{
        .threshold = kSecondTier, .name = "Second palier", .reward = "Un titre"});
    view.looks = looks;
    view.tiers = tiers;
    view.revision = 1;
  }
  // LA GARDE-ROBE SERVIE : le premier look porté en haut, le deuxième acquis
  // au milieu mais caché par le job, la vue d'un styliste en bas, la cape
  // libre.
  void ServeWardrobe() {
    constexpr std::size_t kMidLook = 3;
    view.wardrobe = true;
    view.worn_known = true;
    view.worn[0] =
        ro::ui::ArmoryWornView{.look_item_id = looks[0].item_id, .look_name = looks[0].name};
    view.worn[1] = ro::ui::ArmoryWornView{.look_item_id = looks[kMidLook].item_id,
                                          .look_name = looks[kMidLook].name,
                                          .hidden_job = true};
    view.worn[2] = ro::ui::ArmoryWornView{.transmog_name = "Lunettes du styliste"};
    for (ro::ui::ArmoryLookView& look : looks) {
      look.fits[0] = true;
      look.fits[1] = true;
    }
    looks[0].worn_at[0] = true;
    looks[kMidLook].worn_at[1] = true;
  }

  ArmoryLookSample(const ArmoryLookSample&) = delete;
  ArmoryLookSample& operator=(const ArmoryLookSample&) = delete;
  ArmoryLookSample(ArmoryLookSample&&) = delete;
  ArmoryLookSample& operator=(ArmoryLookSample&&) = delete;
  ~ArmoryLookSample() = default;

  std::vector<std::string> names;
  std::vector<ro::ui::ArmoryLookView> looks;
  std::vector<ro::ui::ArmoryLookTierView> tiers;
  ro::ui::ArmoryLooksView view;
};

// LE JOURNAL : des renommages d'une autre année, la plus large des heures.
[[nodiscard]] inline ro::ui::ArmoryJournalView ArmorySampleJournal() {
  constexpr int kLineCount = 30;
  constexpr std::uint8_t kRename = 11;
  ro::ui::ArmoryJournalView journal;
  for (int rank = 0; rank < kLineCount; ++rank) {
    journal.lines.push_back(
        ro::ui::ArmoryLogLineView{.cursor = static_cast<std::uint64_t>(kLineCount - rank),
                                  .action = kRename,
                                  .when = "28/12/2025 23:58",
                                  .words = "Set renommé ; il s'appelait « Set MVP »",
                                  .item = "Bouclier de Valkyrie [1]",
                                  .set = "Set de chasse",
                                  .who = std::string(kSampleCharacter)});
  }
  journal.read = true;
  journal.more = true;
  return journal;
}

}  // namespace ro::test_support
