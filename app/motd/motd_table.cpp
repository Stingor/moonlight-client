#include "motd/motd_table.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <expected>
#include <format>
#include <set>
#include <utility>

#include <yaml-cpp/yaml.h>

#include "ro/core/log.h"

namespace moonclient {
namespace {

// « AAAA-MM-JJ » : les places des deux tirets, et la longueur entière.
constexpr std::size_t kDateLength = 10;
constexpr std::size_t kFirstDashAt = 4;
constexpr std::size_t kSecondDashAt = 7;
// « RRGGBB », en hexadécimal, un « # » devant admis.
constexpr std::size_t kColorDigits = 6;
constexpr int kHexBase = 16;
// Le début de la seule adresse qu'un bouton ouvre.
constexpr std::string_view kWebAddressPrefix = "https://";

ro::core::Error Refused(std::string detail) {
  return ro::core::Error{ro::core::ErrorCode::kCorruptData,
                         std::string(kMotdTablePath) + " : " + std::move(detail)};
}

[[nodiscard]] std::optional<int> NumberIn(std::string_view digits) {
  int number = 0;
  const auto [end, failure] = std::from_chars(digits.data(), digits.data() + digits.size(), number);
  if (failure != std::errc() || end != digits.data() + digits.size()) {
    return std::nullopt;
  }
  return number;
}

[[nodiscard]] std::optional<std::uint32_t> ColorIn(const YAML::Node& node) {
  if (!node || !node.IsScalar()) {
    return std::nullopt;
  }
  std::string_view written = node.Scalar();
  if (written.starts_with('#')) {
    written.remove_prefix(1);
  }
  std::uint32_t rgb = 0;
  const auto [end, failure] =
      std::from_chars(written.data(), written.data() + written.size(), rgb, kHexBase);
  if (written.size() != kColorDigits || failure != std::errc() ||
      end != written.data() + written.size()) {
    return std::nullopt;
  }
  return rgb;
}

[[nodiscard]] std::string ScalarIn(const YAML::Node& node) {
  return node && node.IsScalar() ? node.Scalar() : std::string();
}

void ReadWelcome(const YAML::Node& listed, std::vector<MotdWelcomeLine>& into) {
  if (!listed || !listed.IsSequence()) {
    return;
  }
  for (const YAML::Node& entry : listed) {
    // Une ligne s'écrit nue, ou en table avec sa couleur.
    MotdWelcomeLine line;
    if (entry.IsMap()) {
      line.text = ReadYamlText(entry["text"]);
      line.rgb = ColorIn(entry["color"]);
    } else {
      line.text = ReadYamlText(entry);
    }
    if (!line.text.empty()) {
      into.push_back(std::move(line));
    }
  }
}

// La nouveauté, ou la raison de l'écarter.
[[nodiscard]] std::expected<MotdNews, std::string> ReadNews(const YAML::Node& entry) {
  if (!entry.IsMap()) {
    return std::unexpected("une entrée de « news » n'est pas une table");
  }
  MotdNews news;
  news.id = ScalarIn(entry["id"]);
  if (news.id.empty()) {
    return std::unexpected("une nouveauté sans « id »");
  }
  news.date = ScalarIn(entry["date"]);
  if (!IsMotdDate(news.date)) {
    return std::unexpected(std::format("« {} » : date illisible", news.id));
  }
  news.expires = ScalarIn(entry["expires"]);
  if (!news.expires.empty() && !IsMotdDate(news.expires)) {
    return std::unexpected(std::format("« {} » : date d'expiration illisible", news.id));
  }
  news.title = ReadYamlText(entry["title"]);
  if (news.title.empty()) {
    return std::unexpected(std::format("« {} » : sans titre", news.id));
  }
  news.text = ReadYamlText(entry["text"]);
  news.command = ScalarIn(entry["command"]);
  news.url = ScalarIn(entry["url"]);
  // ⚠ LE NAVIGATEUR DU SYSTÈME OUVRE AUSSI UN FICHIER OU UN PROGRAMME : seule
  // une page web en https passe.
  if (!news.url.empty() && !news.url.starts_with(kWebAddressPrefix)) {
    return std::unexpected(
        std::format("« {} » : l'adresse n'est pas en {}", news.id, kWebAddressPrefix));
  }
  if (!news.url.empty() && !news.command.empty()) {
    return std::unexpected(std::format("« {} » : « command » et « url » à la fois", news.id));
  }
  news.button = ReadYamlText(entry["button"]);
  if (const YAML::Node icon = entry["icon_item"]; icon && icon.IsScalar()) {
    news.icon_item_id = icon.as<std::uint32_t>(0);
  }
  return news;
}

}  // namespace

bool IsMotdDate(std::string_view date) {
  if (date.size() != kDateLength || date[kFirstDashAt] != '-' || date[kSecondDashAt] != '-') {
    return false;
  }
  const std::optional<int> year = NumberIn(date.substr(0, kFirstDashAt));
  const std::optional<int> month =
      NumberIn(date.substr(kFirstDashAt + 1, kSecondDashAt - kFirstDashAt - 1));
  const std::optional<int> day = NumberIn(date.substr(kSecondDashAt + 1));
  if (!year.has_value() || !month.has_value() || !day.has_value() || *month < 1 || *day < 1) {
    return false;
  }
  return std::chrono::year_month_day(std::chrono::year(*year),
                                     std::chrono::month(static_cast<unsigned>(*month)),
                                     std::chrono::day(static_cast<unsigned>(*day)))
      .ok();
}

std::string MotdToday() {
  const std::chrono::year_month_day today(
      std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now()));
  return std::format("{:04}-{:02}-{:02}", static_cast<int>(today.year()),
                     static_cast<unsigned>(today.month()), static_cast<unsigned>(today.day()));
}

ro::core::Result<MotdTable> MotdTable::Parse(std::string_view yaml_text) {
  MotdTable table;
  // yaml-cpp signale par exception : elle ne franchit pas cette fonction.
  try {
    const YAML::Node whole = YAML::Load(std::string(yaml_text));
    if (!whole.IsMap()) {
      return std::unexpected(Refused("le texte n'est pas une table YAML"));
    }
    const YAML::Node version = whole["version"];
    if (!version || version.as<int>(0) != kMotdTableVersion) {
      return std::unexpected(Refused("version non gérée"));
    }
    ReadWelcome(whole["welcome"], table.welcome_);
    const YAML::Node listed = whole["news"];
    if (listed && listed.IsSequence()) {
      std::set<std::string, std::less<>> ids;
      for (const YAML::Node& entry : listed) {
        std::expected<MotdNews, std::string> news = ReadNews(entry);
        if (!news.has_value()) {
          table.refused_.push_back(std::move(news.error()));
        } else if (!ids.insert(news->id).second) {
          table.refused_.push_back(std::format("« {} » : id répété", news->id));
        } else {
          table.news_.push_back(std::move(*news));
        }
      }
    }
  } catch (const YAML::Exception& failure) {
    return std::unexpected(Refused(failure.what()));
  }
  std::ranges::stable_sort(table.news_, std::ranges::greater(), &MotdNews::date);
  return table;
}

std::string MotdTable::WelcomeWording() const {
  std::string wording;
  for (const MotdWelcomeLine& line : welcome_) {
    for (const auto& [language, text] : line.text.by_language) {
      wording += language;
      wording += ": ";
      wording += text;
      wording += '\n';
    }
  }
  return wording;
}

MotdTable LoadMotdTable(ro::vfs::Vfs& vfs) {
  auto bytes = vfs.Read(kMotdTablePath);
  if (!bytes) {
    ro::core::LogWarning("{} absente — l'encart d'accueil ne paraîtra pas", kMotdTablePath);
    return {};
  }
  auto table = MotdTable::Parse(
      std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()));
  if (!table) {
    ro::core::LogWarning("{} — l'encart d'accueil ne paraîtra pas",
                         ro::core::Describe(table.error()));
    return {};
  }
  for (const std::string& refused : table->refused()) {
    ro::core::LogWarning("{} : nouveauté écartée — {}", kMotdTablePath, refused);
  }
  ro::core::LogInfo("accueil : {} ligne(s) de bienvenue, {} nouveauté(s)", table->welcome().size(),
                    table->news().size());
  return std::move(*table);
}

}  // namespace moonclient
