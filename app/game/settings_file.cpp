#include "game/settings_file.h"

#include <algorithm>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

#include <yaml-cpp/yaml.h>

#include "ro/core/error.h"
#include "ro/core/file_write.h"
#include "ro/core/log.h"
#include "ro/core/utf8_path.h"

#include "game/yaml_load.h"

namespace moonclient {
namespace {

// L'en-tête du fichier. Il s'adresse à qui l'ouvrira dans un éditeur de texte —
// c'est le cas d'usage qui a fait choisir YAML plutôt qu'un format compact.
constexpr std::string_view kFileHeader =
    "# Les réglages de moonclient.\n"
    "#\n"
    "# Une clé absente ou illisible prend sa valeur d'origine ; une clé que ce\n"
    "# client ne connaît pas est CONSERVÉE telle quelle. Le fichier se relit et\n"
    "# se corrige donc à la main sans rien perdre.\n";

// Le document que porte ce texte : une carte, vide pour un texte vide. Rien
// quand il est abîmé ; `why` dit alors pourquoi.
//
// ⚠ LA SEULE EXCEPTION QU'ON ATTRAPE, et elle vient d'une bibliothèque qui
// n'offre pas d'autre voie. Un fichier de réglages abîmé ne doit pas empêcher
// de jouer.
[[nodiscard]] std::optional<YAML::Node> ParseWhole(const std::string& text, std::string* why) {
  try {
    YAML::Node whole = YAML::Load(text);
    return whole.IsMap() ? whole : YAML::Node(YAML::NodeType::Map);
  } catch (const YAML::Exception& failed) {
    *why = failed.what();
    return std::nullopt;
  }
}

// Lit le document, ou rend une carte vide, et laisse dans `text` les octets lus.
// `broken` dit si c'est un ÉCHEC DE LECTURE — un fichier abîmé — et non une
// simple absence : les deux mènent aux défauts, mais seul le premier interdit
// de réécrire.
[[nodiscard]] YAML::Node ReadWhole(const std::filesystem::path& path, bool* broken,
                                   std::string* text) {
  *broken = false;
  text->clear();
  std::string why = "ouverture impossible";
  std::optional<YAML::Node> whole;
  if (std::optional<std::string> read = ReadFileText(path); read.has_value()) {
    *text = std::move(*read);
    whole = ParseWhole(*text, &why);
  }
  if (whole.has_value()) {
    return *whole;
  }
  // ⚠ DEUX CONSÉQUENCES, ET LA SECONDE NE SE DEVINE PAS : les valeurs par
  // défaut s'appliquent, ET `load_failed_` étant posé, plus rien ne s'écrira
  // de toute la partie — pour ne pas écraser un fichier que le joueur peut
  // encore réparer.
  ro::core::LogWarning(
      "réglages : {} illisible ({}) — les valeurs par défaut s'appliquent, et le fichier ne "
      "sera pas réécrit de la partie",
      ro::core::Utf8FromPath(path), why);
  *broken = true;
  return YAML::Node(YAML::NodeType::Map);
}

// La place qu'on réserve par ligne écrite. ⚠ UNE RÉSERVE, PAS UNE BORNE : une
// ligne plus longue s'écrit quand même, elle coûte juste la réallocation que
// cette valeur sert à éviter.
constexpr std::size_t kRoomPerLine = 48;

// UN INTERTITRE DE FICHIER : « # ── Le son ─────────── ». La largeur est celle
// du code du dépôt, pour que les deux se lisent dans la même fenêtre.
constexpr std::size_t kIntertitleWidth = 78;
constexpr std::string_view kIntertitleOpening = "# ── ";
constexpr std::string_view kIntertitleRule = "─";

// LE GROUPE OÙ VA CE QUE CE CLIENT NE CONNAÎT PAS. ⚠ NOMMÉ, et non laissé en
// queue sans titre : sans lui, un joueur qui trouve une clé inconnue au bas de
// son fichier croit à un reste oublié, et l'efface.
constexpr const char* kForeignSection = "Écrit par une autre version, et conservé tel quel";

[[nodiscard]] std::string Intertitle(std::string_view title) {
  std::string line(kIntertitleOpening);
  line += title;
  line += ' ';
  // ⚠ LA LARGEUR SE COMPTE EN CARACTÈRES, PAS EN OCTETS : le filet et les
  // accents sont en UTF-8, donc `size()` compterait trois fois le tiret cadratin
  // et rendrait des lignes deux fois trop courtes.
  std::size_t letters = 0;
  for (const char byte : line) {
    letters += (static_cast<unsigned char>(byte) & 0xC0U) != 0x80U ? 1 : 0;
  }
  while (letters < kIntertitleWidth) {
    line += kIntertitleRule;
    ++letters;
  }
  line += '\n';
  return line;
}

// UNE VALEUR, ÉCRITE COMME YAML L'ATTEND.
//
// ⚠ UN NOMBRE S'ÉCRIT AU PLUS COURT QUI SE RELISE À L'IDENTIQUE : c'est ce que
// `std::format` donne d'un flottant, là où six décimales fixes perdraient la
// dernière et rendraient l'aller-retour inexact.
[[nodiscard]] std::string AsYaml(bool value) { return value ? "true" : "false"; }
[[nodiscard]] std::string AsYaml(int value) { return std::format("{}", value); }
[[nodiscard]] std::string AsYaml(std::uint32_t value) { return std::format("{}", value); }
[[nodiscard]] std::string AsYaml(float value) { return std::format("{}", value); }

// 🔴 UNE CHAÎNE SE CITE TOUJOURS, et ce n'est pas de la prudence : sans
// guillemets, « oui », « 12 » ou « ~ » se relisent en booléen, en nombre ou en
// nul. Deux échappements suffisent dans une chaîne à guillemets doubles.
[[nodiscard]] std::string AsYaml(const std::string& value) {
  std::string quoted;
  quoted.reserve(value.size() + 2);
  quoted += '"';
  for (const char letter : value) {
    if (letter == '"' || letter == '\\') {
      quoted += '\\';
    }
    quoted += letter;
  }
  quoted += '"';
  return quoted;
}

// LA FORME CANONIQUE D'UN SCALAIRE : celle que rend `YAML::Dump`. Un profil
// relu du disque la porte ; la donner aussi à ce qu'on relève fait qu'une
// valeur inchangée se compare égale à elle-même.
[[nodiscard]] std::string Canonical(const std::string& text) {
  try {
    return YAML::Dump(YAML::Load(text));
  } catch (const YAML::Exception&) {
    return text;
  }
}

// CE QUE `node` PORTE, écrit comme ce fichier écrit la valeur de `live` : rien
// quand il n'y a pas de scalaire. ⚠ UNE VALEUR DU MAUVAIS TYPE rend celle de
// `live`, comme à la lecture.
template <typename Live>
[[nodiscard]] std::optional<std::string> TheirText(const Live& live, const YAML::Node& node) {
  if (!node || !node.IsScalar()) {
    return std::nullopt;
  }
  return std::visit(
      [&node](auto* ours) {
        using Held = std::remove_pointer_t<decltype(ours)>;
        return AsYaml(node.as<Held>(*ours));
      },
      live);
}

}  // namespace

SettingsFile::SettingsFile(std::filesystem::path path) : path_(std::move(path)) {}

void SettingsFile::Add(std::string key, Live live, Value fallback) {
  // ⚠ CE QU'ON DÉCLARE CESSE D'ÊTRE ÉTRANGER. Déclarer APRÈS la lecture n'est
  // pas l'ordre à suivre — le défaut vient de la valeur présente à la
  // déclaration —, mais rien ne l'empêche, et sans cette ligne la clé
  // sortirait DEUX FOIS : une par le relevé des étrangères, une par la table.
  // ⚠ SANS COÛT DANS L'ORDRE NORMAL : `foreign_` est alors vide.
  std::erase_if(foreign_, [&key](const auto& pair) { return pair.first == key; });
  entries_.push_back(Entry{.key = std::move(key),
                           .live = live,
                           .fallback = std::move(fallback),
                           .heading = std::move(pending_section_),
                           .machine = machine_depth_ > 0,
                           .page = page_});
  pending_section_.clear();
}

void SettingsFile::Section(std::string title) { pending_section_ = std::move(title); }

void SettingsFile::Retire(std::string key) {
  // ⚠ MÊME GARDE QUE `Add`, et pour la même raison : appelée après la lecture,
  // elle doit encore pouvoir défaire ce que le relevé a gardé.
  std::erase_if(foreign_, [&key](const auto& pair) { return pair.first == key; });
  retired_.push_back(std::move(key));
}

void SettingsFile::Declare(std::string key, bool* value) { Add(std::move(key), value, *value); }

void SettingsFile::Declare(std::string key, int* value) { Add(std::move(key), value, *value); }

void SettingsFile::Declare(std::string key, float* value) { Add(std::move(key), value, *value); }

void SettingsFile::Declare(std::string key, std::uint32_t* value) {
  Add(std::move(key), value, *value);
}

void SettingsFile::Declare(std::string key, std::string* value) {
  Add(std::move(key), value, *value);
}

void SettingsFile::Load() {
  std::error_code missing;
  // ⚠ UN FICHIER ABSENT EST DÉJÀ EN ATTENTE D'ÉCRITURE, et c'est délibéré :
  // sans cela, un joueur qui n'a touché à aucun réglage n'aurait jamais de
  // fichier à ouvrir, et ne saurait donc pas qu'il peut le corriger à la main.
  const bool first_time = !std::filesystem::exists(path_, missing);
  const YAML::Node whole = ReadWhole(path_, &load_failed_, &disk_text_);
  const bool found_dead = NoteForeign(whole);

  for (Entry& entry : entries_) {
    const YAML::Node node = whole[entry.key];
    // `as<T>(repli)` ne lance pas : une valeur du mauvais type laisse le défaut.
    // Absente, le défaut reste.
    if (node && node.IsScalar()) {
      std::visit(
          [&node](auto* live) {
            using Held = std::remove_pointer_t<decltype(live)>;
            *live = node.as<Held>(*live);
          },
          entry.live);
    }
    entry.synced = std::visit([](auto* live) { return AsYaml(*live); }, entry.live);
  }
  // ⚠ UNE CLÉ MORTE TROUVÉE MET LE FICHIER EN ATTENTE D'ÉCRITURE, comme un
  // fichier absent : sinon elle survivrait jusqu'au jour où le joueur touche un
  // réglage, c'est-à-dire indéfiniment pour qui n'ouvre jamais les options.
  if (first_time || found_dead) {
    Touch();
  }
}

// ── CE QUE CE CLIENT NE CONNAÎT PAS ──────────────────────────────────────────
//
// ⚠ GARDÉ EN TEXTE, jamais réinterprété : on ne sait pas ce que c'est, donc on
// ne sait pas non plus le corriger. `YAML::Dump` rend la forme qu'il avait.
bool SettingsFile::NoteForeign(const YAML::Node& whole) {
  foreign_.clear();
  bool found_dead = false;
  for (const auto& pair : whole) {
    if (!pair.first.IsScalar()) {
      continue;
    }
    std::string key = pair.first.Scalar();
    const bool ours = std::any_of(entries_.begin(), entries_.end(),
                                  [&key](const Entry& entry) { return entry.key == key; });
    // ⚠ UNE CLÉ RETIRÉE N'EST PAS ÉTRANGÈRE, elle est MORTE : on la connaît
    // assez pour savoir qu'elle ne reviendra pas. Voir `Retire`.
    const bool dead = std::find(retired_.begin(), retired_.end(), key) != retired_.end();
    found_dead = found_dead || dead;
    if (!ours && !dead) {
      foreign_.emplace_back(std::move(key), YAML::Dump(pair.second));
    }
  }
  return found_dead;
}

void SettingsFile::RestoreEntry(const Entry& entry) {
  std::visit(
      [](auto* live, const auto& fallback) {
        using Held = std::remove_pointer_t<decltype(live)>;
        if constexpr (std::is_same_v<Held, std::decay_t<decltype(fallback)>>) {
          *live = fallback;
        }
      },
      entry.live, entry.fallback);
}

void SettingsFile::RestoreDefaults() {
  for (const Entry& entry : entries_) {
    RestoreEntry(entry);
  }
}

void SettingsFile::RestoreDefaults(int page) {
  for (const Entry& entry : entries_) {
    if (entry.page == page) {
      RestoreEntry(entry);
    }
  }
}

void SettingsFile::RestoreDefault(std::string_view key) {
  for (const Entry& entry : entries_) {
    if (entry.key == key) {
      RestoreEntry(entry);
    }
  }
}

int SettingsFile::PageOf(std::string_view key) const {
  const auto found = std::find_if(entries_.begin(), entries_.end(),
                                  [key](const Entry& entry) { return entry.key == key; });
  return found == entries_.end() ? kNoSettingsPage : found->page;
}

bool SettingsFile::HasPage(int page) const {
  return std::any_of(entries_.begin(), entries_.end(),
                     [page](const Entry& entry) { return entry.page == page; });
}

bool SettingsFile::PageHoldsMachine(int page) const {
  return std::any_of(entries_.begin(), entries_.end(),
                     [page](const Entry& entry) { return entry.page == page && entry.machine; });
}

SettingsValues SettingsFile::Values() const {
  SettingsValues values;
  for (const Entry& entry : entries_) {
    values.emplace(entry.key,
                   Canonical(std::visit([](auto* live) { return AsYaml(*live); }, entry.live)));
  }
  return values;
}

SettingsValues SettingsFile::SharedValues() const {
  SettingsValues values;
  for (const Entry& entry : entries_) {
    if (!entry.machine) {
      values.emplace(entry.key,
                     Canonical(std::visit([](auto* live) { return AsYaml(*live); }, entry.live)));
    }
  }
  return values;
}

SettingsValues SettingsFile::SharedDefaults() const {
  SettingsValues values;
  for (const Entry& entry : entries_) {
    if (!entry.machine) {
      values.emplace(entry.key,
                     Canonical(std::visit([](const auto& fallback) { return AsYaml(fallback); },
                                          entry.fallback)));
    }
  }
  return values;
}

void SettingsFile::AssignShared(const SettingsValues& values) {
  for (const Entry& entry : entries_) {
    if (entry.machine) {
      continue;
    }
    // ⚠ D'ABORD LE DÉFAUT : une clé absente ou illisible le garde.
    std::visit(
        [](auto* live, const auto& fallback) {
          using Held = std::remove_pointer_t<decltype(live)>;
          if constexpr (std::is_same_v<Held, std::decay_t<decltype(fallback)>>) {
            *live = fallback;
          }
        },
        entry.live, entry.fallback);
    const auto found = values.find(entry.key);
    if (found == values.end()) {
      continue;
    }
    YAML::Node node;
    try {
      node = YAML::Load(found->second);
    } catch (const YAML::Exception&) {
      continue;
    }
    if (!node.IsScalar()) {
      continue;
    }
    // `as<T>(repli)` ne lance pas : une valeur du mauvais type laisse le défaut.
    std::visit(
        [&node](auto* live) {
          using Held = std::remove_pointer_t<decltype(live)>;
          *live = node.as<Held>(*live);
        },
        entry.live);
  }
}

void SettingsFile::Touch() noexcept {
  dirty_ = true;
  restart_ = true;
  ++revision_;
}

void SettingsFile::Tick(std::uint32_t now_ms) {
  if (!dirty_) {
    return;
  }
  if (restart_) {
    restart_ = false;
    dirty_since_ms_ = now_ms;
    return;
  }
  if (now_ms - dirty_since_ms_ < kSettingsFlushDelayMs) {
    return;
  }
  Flush();
}

void SettingsFile::Flush() {
  if (!dirty_) {
    return;
  }
  // ⚠ RETENU MÊME SI L'ÉCRITURE ÉCHOUE. Le contraire ferait réessayer soixante
  // fois par seconde sur un dossier en lecture seule, et noierait le journal
  // sous le même avertissement.
  dirty_ = false;
  restart_ = false;
  if (load_failed_) {
    ro::core::LogWarning("réglages : écriture refusée, la dernière lecture de {} avait échoué",
                         ro::core::Utf8FromPath(path_));
    return;
  }
  Write();
}

void SettingsFile::Write() {
  // 🔴 ÉCRIT À LA MAIN, ET C'EST UNE MESURE QUI L'A DÉCIDÉ. Ce fichier est un
  // mapping PLAT — une ligne par clé —, et le construire dans un `YAML::Node`
  // coûtait 314 ms pour huit cents clés : `node[clé] = valeur` cherche la clé
  // par un parcours LINÉAIRE de ce qui est déjà là, donc le remplissage est
  // quadratique. La même sortie écrite directement coûte 1 ms.
  //
  // Le joueur le voyait comme un FIGEMENT du jeu à chaque réglage touché dans un
  // panneau : l'écriture se fait sur le fil qui dessine, et une demi-seconde y
  // est trente images perdues. Voir `tests/app/settings_file_bench.cpp`, qui
  // reprend la mesure.
  //
  // ⚠ CE QU'ON NE CONNAÎT PAS RESTE : les clés étrangères relevées sont
  // réécrites telles quelles. Un réglage posé par une version plus récente
  // survit donc à une partie jouée avec celle-ci.
  //
  // 🔴 UN AUTRE CLIENT A PU ÉCRIRE DEPUIS : voir l'en-tête. Ce qu'il a posé
  // l'emporte alors sur tout ce que celui-ci n'a pas changé.
  YAML::Node theirs;
  if (const std::optional<std::string> on_disk = ReadFileText(path_);
      on_disk.has_value() && *on_disk != disk_text_) {
    std::string why;
    // ⚠ UN FICHIER ABÎMÉ NE DIT RIEN, et ses étrangères relevées restent : il
    // s'écrit alors depuis ce que ce client tient, comme avant.
    if (std::optional<YAML::Node> whole = ParseWhole(*on_disk, &why); whole.has_value()) {
      theirs = *whole;
      static_cast<void>(NoteForeign(theirs));
    }
  }
  const YAML::Node& theirs_read = theirs;
  // ⚠ RETENUES SEULEMENT SI L'ÉCRITURE RÉUSSIT : sans quoi le prochain essai
  // croirait la valeur déjà sur le disque, et prendrait celle de l'autre.
  std::vector<std::string> synced;
  synced.reserve(entries_.size());

  std::string text(kFileHeader);
  // Une ligne fait rarement plus de quarante caractères ; réserver évite une
  // dizaine de réallocations sur un fichier de huit cents clés.
  text.reserve(kFileHeader.size() + (entries_.size() + foreign_.size()) * kRoomPerLine);
  for (const Entry& entry : entries_) {
    if (!entry.heading.empty()) {
      text += '\n';
      text += Intertitle(entry.heading);
    }
    text += entry.key;
    text += ": ";
    std::string ours = std::visit([](auto* live) { return AsYaml(*live); }, entry.live);
    std::optional<std::string> kept;
    if (ours == entry.synced && theirs_read.IsMap()) {
      kept = TheirText(entry.live, theirs_read[entry.key]);
    }
    text += kept.value_or(ours);
    text += '\n';
    synced.push_back(std::move(ours));
  }
  if (!foreign_.empty()) {
    text += '\n';
    text += Intertitle(kForeignSection);
  }
  for (const auto& [key, value] : foreign_) {
    text += key;
    text += ": ";
    text += value;
    text += '\n';
  }
  if (const ro::core::Result<void> written = ro::core::WriteFileAtomically(path_, text); !written) {
    // ⚠ UN LIBELLÉ À ELLE : la fenêtre de journal ne garde que le TEXTE, et
    // celui-ci était mot pour mot celui de l'échec de LECTURE.
    ro::core::LogWarning(
        "réglages : écriture impossible ({}) — ce qui vient d'être réglé sera réécrit au "
        "prochain changement",
        ro::core::Describe(written.error()));
    return;
  }
  disk_text_ = std::move(text);
  for (std::size_t rank = 0; rank < entries_.size(); ++rank) {
    entries_[rank].synced = std::move(synced[rank]);
  }
}

}  // namespace moonclient
