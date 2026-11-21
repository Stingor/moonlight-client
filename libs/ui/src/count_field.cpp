// Le champ d'une quantité, borné pendant la frappe. Voir l'en-tête.

#include "ro/ui/count_field.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdio>
#include <string>
#include <system_error>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/skin_widgets.h"

namespace ro::ui {
namespace {

// Assez pour le plus grand `int`, son signe et le NUL.
constexpr std::size_t kCountFieldBytes = 12;

[[nodiscard]] bool IsDigit(ImWchar typed) noexcept { return typed >= '0' && typed <= '9'; }

int KeepWithinMost(ImGuiInputTextCallbackData* data) {
  if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter) {
    // Un chiffre passe ; tout le reste est écarté.
    return IsDigit(data->EventChar) ? 0 : 1;
  }
  const int most = *static_cast<const int*>(data->UserData);
  if (const std::optional<std::string> bounded = CountTextBeyond(
          std::string_view(data->Buf, static_cast<std::size_t>(data->BufTextLen)), most);
      bounded.has_value()) {
    data->DeleteChars(0, data->BufTextLen);
    data->InsertChars(0, bounded->c_str());
  }
  return 0;
}

bool CountFieldWith(const char* id, int& amount, int most, ImGuiInputTextFlags extra) {
  std::array<char, kCountFieldBytes> text = {};
  std::snprintf(text.data(), text.size(), "%d", amount);
  int bound = most;
  const bool edited =
      ImGui::InputText(id, text.data(), text.size(),
                       ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_CallbackEdit |
                           ImGuiInputTextFlags_AutoSelectAll | extra,
                       &KeepWithinMost, &bound);
  if (edited) {
    int typed = 0;
    const char* const last = text.data() + std::char_traits<char>::length(text.data());
    if (std::from_chars(text.data(), last, typed).ec != std::errc()) {
      typed = 0;
    }
    amount = typed;
  }
  return edited;
}

}  // namespace

std::optional<std::string> CountTextBeyond(std::string_view typed, int most) {
  long long value = 0;
  const auto [end, error] = std::from_chars(typed.data(), typed.data() + typed.size(), value);
  if (error == std::errc::result_out_of_range || (error == std::errc() && value > most)) {
    return std::to_string(most);
  }
  return std::nullopt;
}

bool CountField(const char* id, int& amount, int most) {
  return CountFieldWith(id, amount, most, ImGuiInputTextFlags_None);
}

bool CountFieldEntered(const char* id, int& amount, int most) {
  return CountFieldWith(id, amount, most, ImGuiInputTextFlags_EnterReturnsTrue);
}

void DestinationFullTooltip() {
  SkinTooltip(core::Tr("La pile de destination est pleine : elle ne peut plus en recevoir."));
}

int MovableAmount(int amount, std::optional<int> room) noexcept {
  const int held = std::max(amount, 0);
  return room.has_value() ? std::clamp(*room, 0, held) : held;
}

}  // namespace ro::ui
