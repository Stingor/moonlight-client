// Les lignes du journal de l'armurerie en mots. Voir `armory_log_words.h`.

#include "items/armory_log_words.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>

#include "ro/core/i18n.h"
#include "ro/core/local_time.h"
#include "ro/sim/armory.h"
#include "ro/ui/armory_set_model.h"

namespace moonclient {
namespace {

using ro::sim::ArmoryLogAction;
using ro::sim::ArmoryLogLine;

constexpr std::size_t kWhenBytes = 32;
constexpr std::size_t kWordsBytes = 192;
// La marque d'une ligne de style tient dans l'octet bas de son champ.
constexpr std::int32_t kHueMask = 0xFF;

[[nodiscard]] int Amount(const ArmoryLogLine& line) noexcept { return line.amount; }
[[nodiscard]] int Left(const ArmoryLogLine& line) noexcept { return line.amount_left; }

// LA PLACE D'UN SET, par son nom, et son étage.
[[nodiscard]] const char* PlaceOf(const ArmoryLogLine& line) noexcept {
  return ro::ui::ArmoryPlaceLabel(
      static_cast<std::uint8_t>(line.slot % ro::sim::kArmorySetPlaceCount));
}
[[nodiscard]] bool CostumeLayer(const ArmoryLogLine& line) noexcept {
  return line.slot >= ro::sim::kArmorySetPlaceCount;
}

// LA MARQUE ET LE VERROU : ce qui a changé des deux.
[[nodiscard]] std::string StyleWords(const ArmoryLogLine& line) {
  const bool locked = line.amount != 0;
  const bool was_locked = (line.amount_left & ro::sim::kArmoryLogWasLockedBit) != 0;
  if (locked != was_locked) {
    return locked ? ro::core::Tr("Set verrouillé") : ro::core::Tr("Set déverrouillé");
  }
  const auto hue =
      static_cast<std::uint8_t>(line.detail >= 0 && line.detail <= kHueMask ? line.detail : 0);
  std::array<char, kWordsBytes> words{};
  std::snprintf(words.data(), words.size(), ro::core::Tr("Marque : %s"),
                ro::ui::ArmorySetHueLabel(hue));
  return words.data();
}

// LE GESTE EN MOTS.
[[nodiscard]] std::string WordsOf(const ArmoryLogLine& line) {
  std::array<char, kWordsBytes> words{};
  switch (static_cast<ArmoryLogAction>(line.action)) {
    case ArmoryLogAction::kDeposit:
      return line.detail != 0 ? ro::core::Tr("Revenue à l'armurerie")
                              : ro::core::Tr("Rangée dans l'armurerie");
    case ArmoryLogAction::kWithdraw:
      return ro::core::Tr("Reprise de l'armurerie");
    case ArmoryLogAction::kReturnWas:
      return ro::core::Tr("Revenue modifiée ; elle était ainsi");
    case ArmoryLogAction::kRowDropped:
      return ro::core::Tr("Sa ligne part : plus aucun set ne la cite");
    case ArmoryLogAction::kRegistered:
      return ro::core::Tr("Inscrite à l'armurerie, portée");
    case ArmoryLogAction::kDepositUnworn:
      std::snprintf(words.data(), words.size(),
                    ro::core::Tr("Équipement non porté rangé : %d, %d resté(s)"), Amount(line),
                    Left(line));
      return words.data();
    case ArmoryLogAction::kLook:
      return ro::core::Tr("Ouvre un look de la collection");
    case ArmoryLogAction::kFavorite:
      return line.amount != 0 ? ro::core::Tr("Étoile posée") : ro::core::Tr("Étoile retirée");
    case ArmoryLogAction::kLookUnlock:
      return ro::core::Tr("Liée au compte : son look est débloqué");
    case ArmoryLogAction::kSetCreate:
      if ((line.detail & ro::sim::kArmoryLogFromWornBit) != 0) {
        std::snprintf(words.data(), words.size(),
                      ro::core::Tr("Set créé depuis ce qui était porté : %d place(s)"),
                      Amount(line));
      } else {
        std::snprintf(words.data(), words.size(), ro::core::Tr("Set créé : %d place(s)"),
                      Amount(line));
      }
      return words.data();
    case ArmoryLogAction::kSetRename:
      std::snprintf(words.data(), words.size(), ro::core::Tr("Set renommé ; il s'appelait « %s »"),
                    line.set_name_was.c_str());
      return words.data();
    case ArmoryLogAction::kSetDelete:
      return ro::core::Tr("Set supprimé");
    case ArmoryLogAction::kSetPlace:
      if (CostumeLayer(line)) {
        std::snprintf(words.data(), words.size(), ro::core::Tr("Posée au set, costume : %s"),
                      PlaceOf(line));
      } else {
        std::snprintf(words.data(), words.size(), ro::core::Tr("Posée au set : %s"), PlaceOf(line));
      }
      return words.data();
    case ArmoryLogAction::kSetClear:
      if (CostumeLayer(line)) {
        std::snprintf(words.data(), words.size(), ro::core::Tr("Ôtée du set, costume : %s"),
                      PlaceOf(line));
      } else {
        std::snprintf(words.data(), words.size(), ro::core::Tr("Ôtée du set : %s"), PlaceOf(line));
      }
      return words.data();
    case ArmoryLogAction::kSetTake:
      std::snprintf(words.data(), words.size(),
                    ro::core::Tr("Set pris dans l'Inventory : %d pièce(s), %d laissée(s)"),
                    Amount(line), Left(line));
      return words.data();
    case ArmoryLogAction::kSetWear:
      return ro::core::Tr("Set porté");
    case ArmoryLogAction::kSetStore:
      return ro::core::Tr("Set rangé");
    case ArmoryLogAction::kSetCopy:
      std::snprintf(words.data(), words.size(), ro::core::Tr("Set copié : %d place(s)"),
                    Amount(line));
      return words.data();
    case ArmoryLogAction::kStaffRestore:
      std::snprintf(words.data(), words.size(),
                    ro::core::Tr("Rendues au storage par le staff : %d pièce(s)"), Amount(line));
      return words.data();
    case ArmoryLogAction::kStaffRestored:
      return ro::core::Tr("Rendue au storage par le staff");
    case ArmoryLogAction::kStaffSettle:
      return line.amount != 0 ? ro::core::Tr("Le staff tranche : la pièce va dans l'Inventory")
                              : ro::core::Tr("Le staff tranche : la pièce revient à l'armurerie");
    case ArmoryLogAction::kTransitToBag:
      return ro::core::Tr("Transit réglé : la pièce est dans l'Inventory");
    case ArmoryLogAction::kTransitToArmory:
      return ro::core::Tr("Transit réglé : la pièce revient à l'armurerie");
    case ArmoryLogAction::kTransitEarly:
      return ro::core::Tr("Transit levé : la pièce quittait l'Inventory par une autre voie");
    case ArmoryLogAction::kDepositMany:
      std::snprintf(words.data(), words.size(),
                    ro::core::Tr("Rangement groupé : %d rangée(s), %d non faite(s)"), Amount(line),
                    Left(line));
      return words.data();
    case ArmoryLogAction::kWithdrawMany:
      std::snprintf(words.data(), words.size(),
                    ro::core::Tr("Retrait groupé : %d reprise(s), %d non faite(s)"), Amount(line),
                    Left(line));
      return words.data();
    case ArmoryLogAction::kSetStyle:
      return StyleWords(line);
    case ArmoryLogAction::kSetMove:
      return ro::core::Tr("Set déplacé");
  }
  return ro::core::Tr("Autre geste");
}

}  // namespace

std::string ArmoryLogWhen(std::uint32_t unix_s, std::time_t now_s) {
  std::tm local{};
  std::tm today{};
  if (!ro::core::ToLocalTime(static_cast<std::time_t>(unix_s), local) ||
      !ro::core::ToLocalTime(now_s, today)) {
    return {};
  }
  // Une ligne d'une autre année que l'année courante la dit. Les formats sont
  // des littéraux : un format choisi à l'exécution n'est plus vérifié.
  std::array<char, kWhenBytes> text{};
  const std::size_t written =
      local.tm_year == today.tm_year
          ? std::strftime(text.data(), text.size(), "%d/%m %H:%M", &local)
          : std::strftime(text.data(), text.size(), "%d/%m/%Y %H:%M", &local);
  if (written == 0) {
    return {};
  }
  return text.data();
}

ro::ui::ArmoryLogLineView ArmoryLogLineViewOf(const ArmoryLogLine& line, const ArmoryTables& tables,
                                              std::time_t now_s) {
  return ro::ui::ArmoryLogLineView{
      .cursor = line.cursor,
      .action = line.action,
      .cause = line.cause,
      .when = ArmoryLogWhen(line.time_unix_s, now_s),
      .words = WordsOf(line),
      .item = line.item.item_id != 0 ? ArmoryPieceName(line.item, tables) : std::string(),
      .set = line.set_name,
      .who =
          ro::sim::ArmoryLogByStaff(line) ? std::string(ro::core::Tr("le staff")) : line.char_name};
}

}  // namespace moonclient
