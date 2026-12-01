#include "game/server_choice.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>

#include "ro/core/ascii.h"

namespace moonclient {

bool IsLocalHost(std::string_view host) {
  using std::string_view_literals::operator""sv;
  static constexpr std::array kLocalNames = {"127.0.0.1"sv, "localhost"sv, "::1"sv, "[::1]"sv};
  return std::ranges::any_of(kLocalNames, [host](std::string_view local) {
    return ro::core::AsciiEqualsFolded(host, local);
  });
}

bool SameServer(const ServerAddress& left, const ServerAddress& right) {
  return left.port == right.port && (ro::core::AsciiEqualsFolded(left.host, right.host) ||
                                     (IsLocalHost(left.host) && IsLocalHost(right.host)));
}

std::string WebLoginOriginOf(std::string_view declared, bool test,
                             std::string_view default_origin) {
  if (!declared.empty()) {
    return std::string(declared);
  }
  return test ? std::string() : std::string(default_origin);
}

std::vector<ServerChoice> ComposeServerChoices(std::span<const ServerEntry> listed,
                                               const ServerAddress& test_server, bool test_detected,
                                               std::string_view default_web_origin) {
  std::vector<ServerChoice> choices;
  bool test_listed = false;
  for (const ServerEntry& entry : listed) {
    const ServerAddress address{.host = entry.address, .port = entry.port};
    const bool is_test_server = SameServer(address, test_server);
    test_listed = test_listed || is_test_server;
    const bool test = is_test_server || IsLocalHost(entry.address);
    choices.push_back(
        ServerChoice{.name = entry.name,
                     .address = address,
                     .test = test,
                     .web_origin = WebLoginOriginOf(entry.web_login, test, default_web_origin)});
  }
  if (test_detected && !test_listed) {
    choices.push_back(ServerChoice{.address = test_server, .test = true, .probed = true});
  }
  return choices;
}

std::string ServerMemoryKey(const ServerAddress& address) {
  return address.host + ":" + std::to_string(address.port);
}

std::size_t PreferredServer(std::span<const ServerChoice> choices, std::string_view remembered,
                            const ServerAddress& test_server, bool test_detected) {
  if (remembered.empty()) {
    return 0;
  }
  const std::optional<ServerAddress> wanted = ParseServerAddress(remembered);
  if (!wanted.has_value() || (!test_detected && SameServer(*wanted, test_server))) {
    return 0;
  }
  const auto found = std::ranges::find_if(
      choices, [&wanted](const ServerChoice& one) { return SameServer(one.address, *wanted); });
  return found == choices.end() ? 0 : static_cast<std::size_t>(found - choices.begin());
}

ServerOffer OfferServers(std::span<const ServerEntry> listed, const ServerAddress& test_server,
                         bool test_detected, std::string_view remembered,
                         std::string_view default_web_origin, ServerTarget target) {
  const bool offer_test = test_detected || target == ServerTarget::kTest;
  ServerOffer offer{.entries =
                        ComposeServerChoices(listed, test_server, offer_test, default_web_origin)};
  const auto rank_of = [&offer](const auto& wanted) {
    const auto found = std::ranges::find_if(offer.entries, wanted);
    return found == offer.entries.end() ? std::size_t{0}
                                        : static_cast<std::size_t>(found - offer.entries.begin());
  };
  switch (target) {
    case ServerTarget::kRemembered:
      offer.chosen = PreferredServer(offer.entries, remembered, test_server, test_detected);
      break;
    case ServerTarget::kLive:
      offer.chosen = rank_of([](const ServerChoice& one) { return !one.test; });
      break;
    case ServerTarget::kTest:
      offer.chosen = rank_of(
          [&test_server](const ServerChoice& one) { return SameServer(one.address, test_server); });
      break;
  }
  return offer;
}

}  // namespace moonclient
