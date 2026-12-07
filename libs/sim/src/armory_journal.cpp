#include "ro/sim/armory_journal.h"

#include <algorithm>
#include <utility>

namespace ro::sim {
namespace {

[[nodiscard]] constexpr bool StaffAction(std::uint8_t action) noexcept {
  return action == static_cast<std::uint8_t>(ArmoryLogAction::kStaffRestore) ||
         action == static_cast<std::uint8_t>(ArmoryLogAction::kStaffRestored) ||
         action == static_cast<std::uint8_t>(ArmoryLogAction::kStaffSettle);
}

}  // namespace

bool ArmoryLogByStaff(const ArmoryLogLine& line) noexcept {
  return StaffAction(line.action) || StaffAction(line.cause);
}

void ArmoryJournal::NoteAsked(std::uint64_t before, std::uint32_t limit) noexcept {
  asked_before_ = before;
  asked_limit_ = limit;
  asking_ = true;
  unreadable_ = false;
  pending_.clear();
}

void ArmoryJournal::ReceivePage(std::vector<ArmoryLogLine> lines) {
  if (!asking_) {
    return;
  }
  pending_ = std::move(lines);
}

void ArmoryJournal::ReceiveVerdict(std::uint32_t limit, bool done, std::uint16_t count,
                                   std::uint16_t remaining) {
  if (!asking_) {
    return;
  }
  if (limit != asked_limit_) {
    pending_.clear();
    return;
  }
  asking_ = false;
  // UNE PAGE QUI N'A PAS SES LIGNES — illisible, ou perdue — ne se pose pas :
  // ce qui était lu ne passe pas pour frais.
  if (done && pending_.size() != count) {
    unreadable_ = true;
  } else if (done) {
    if (asked_before_ == 0) {
      lines_ = std::move(pending_);
    } else {
      // UNE LIGNE QUI NE PRÉCÈDE PAS la plus ancienne lue serait un doublon.
      const std::uint64_t oldest = oldest_cursor();
      for (ArmoryLogLine& line : pending_) {
        if (oldest == 0 || line.cursor < oldest) {
          lines_.push_back(std::move(line));
        }
      }
    }
    read_ = true;
    more_ = remaining != 0;
  }
  pending_.clear();
  ++revision_;
}

void ArmoryJournal::Expire() noexcept {
  asking_ = false;
  pending_.clear();
  ++expired_asks_;
  ++revision_;
}

std::uint32_t ArmoryJournal::next_limit() const noexcept {
  return static_cast<std::uint32_t>(kArmoryLogPage) -
         expired_asks_ % static_cast<std::uint32_t>(kArmoryLogPageSizes);
}

void ArmoryJournal::Forget() {
  lines_.clear();
  pending_.clear();
  asked_before_ = 0;
  asking_ = false;
  read_ = false;
  more_ = false;
  unreadable_ = false;
  ++revision_;
}

std::uint64_t ArmoryJournal::oldest_cursor() const noexcept {
  return lines_.empty() ? 0 : lines_.back().cursor;
}

}  // namespace ro::sim
