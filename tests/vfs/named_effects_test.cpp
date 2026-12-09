#include "ro/vfs/named_effects.h"

#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/error.h"
#include "ro/vfs/vfs.h"

#include "support/temp_directory.h"

using ro::core::ErrorCode;
using ro::test_support::TempDirectory;
using ro::vfs::NamedEffect;
using ro::vfs::NamedEffectTable;
using ro::vfs::ReadNamedEffects;
using ro::vfs::Vfs;

namespace {

// Deux fiches réelles, telles que la conversion les écrit : un champ qui vaut
// son défaut n'y figure pas.
constexpr std::string_view kTwoEntries =
    "version: 1\n"
    "effects:\n"
    "  jack_frost_nova_loop_bottom:\n"
    "    file: HYPER_NOVICE\\HN_JACK_FROST_NOVA\\jack_frost_nova\\jack_frost_nova_loop_bottom.str\n"
    "    sound: effect\\HYPER_NOVICE\\hn_jack_frost_nova01.wav\n"
    "    offset_y: 12.0\n"
    "    start_delay_ms: 496\n"
    "    infinite: true\n"
    "    floor: true\n"
    "    sound_loop: true\n"
    "  kunaiarea_01_start:\n"
    "    file: SHINKIRO_SHIRANUI\\NPC_KINAI\\kunaiarea_01_start.str\n"
    "    sound: effect\\SHINKIRO_SHIRANUI\\SS_KUNAIAREA_1.wav\n"
    "    offset_y: 9.0\n";

}  // namespace

TEST_CASE("Effets nommés : une fiche se relit champ par champ", "[vfs][named_effects]") {
  const auto table = NamedEffectTable::Parse(kTwoEntries);
  REQUIRE(table.has_value());
  REQUIRE(table->entries().size() == 2);

  const NamedEffect* loop = table->Find("jack_frost_nova_loop_bottom");
  REQUIRE(loop != nullptr);
  CHECK(loop->file ==
        "HYPER_NOVICE\\HN_JACK_FROST_NOVA\\jack_frost_nova\\jack_frost_nova_loop_bottom.str");
  CHECK(loop->sound == "effect\\HYPER_NOVICE\\hn_jack_frost_nova01.wav");
  CHECK(loop->offset_x == 0.0F);
  CHECK(loop->offset_y == 12.0F);
  // Le délai est en MILLISECONDES : c'est le client qui le divise par seize
  // pour en faire des tics. Le ranger déjà divisé perdrait les fiches dont il
  // ne tombe pas juste — 391 en est une.
  CHECK(loop->start_delay_ms == 496);
  CHECK(loop->quake_delay_ticks == -1);
  CHECK(loop->is_infinite);
  CHECK(loop->is_floor);
  CHECK(loop->is_sound_loop);
  CHECK_FALSE(loop->is_above_ui);
  CHECK_FALSE(loop->is_to_ground);

  const NamedEffect* start = table->Find("kunaiarea_01_start");
  REQUIRE(start != nullptr);
  CHECK(start->offset_y == 9.0F);
  CHECK(start->start_delay_ms == 0);
  CHECK_FALSE(start->is_infinite);
}

TEST_CASE("Effets nommés : la recherche abaisse la casse, comme le client",
          "[vfs][named_effects]") {
  const auto table = NamedEffectTable::Parse(kTwoEntries);
  REQUIRE(table.has_value());

  // Le client abaisse la clé avant de la ranger, et la recherche subit la même
  // transformation que le rangement.
  CHECK(table->Find("KUNAIAREA_01_START") != nullptr);
  CHECK(table->Find("Kunaiarea_01_Start") == table->Find("kunaiarea_01_start"));
  CHECK(table->Find("kunaiarea_00_start") == nullptr);
}

TEST_CASE("Effets nommés : la table est TRIÉE par nom", "[vfs][named_effects]") {
  // Le rang d'une fiche dans cet ordre est ce dont le client fait un
  // identifiant, en lui ajoutant dix mille. Rendre les fiches dans l'ordre de
  // la table au lieu de l'ordre trié perdrait cette correspondance.
  const auto table = NamedEffectTable::Parse(
      "version: 1\n"
      "effects:\n"
      "  zzz: {file: z.str}\n"
      "  AAA: {file: a.str}\n"
      "  mmm: {file: m.str}\n");
  REQUIRE(table.has_value());
  REQUIRE(table->entries().size() == 3);
  CHECK(table->entries()[0].name == "aaa");
  CHECK(table->entries()[1].name == "mmm");
  CHECK(table->entries()[2].name == "zzz");
}

TEST_CASE("Effets nommés : deux noms de même casse rendent le premier", "[vfs][named_effects]") {
  // Le client n'insère pas une clé déjà présente : c'est la première fiche qui
  // reste.
  const auto table = NamedEffectTable::Parse(
      "version: 1\n"
      "effects:\n"
      "  Double: {file: premier.str}\n"
      "  double: {file: second.str}\n");
  REQUIRE(table.has_value());
  REQUIRE(table->Find("double") != nullptr);
  CHECK(table->Find("double")->file == "premier.str");
}

TEST_CASE("Effets nommés : un champ absent prend son défaut", "[vfs][named_effects]") {
  // La fiche MODÈLE que porte une version du fichier, sans aucun chemin, se lit
  // quand même : refuser la table pour elle priverait le joueur des autres.
  //
  // QuakeDelay absent ne vaut pas ZÉRO : zéro ferait trembler l'écran à chaque
  // pose. Le défaut est -1, qui veut dire AUCUNE secousse.
  const auto table = NamedEffectTable::Parse(
      "version: 1\n"
      "effects:\n"
      "  modele: {}\n"
      "  maigre: {file: seul.str}\n");
  REQUIRE(table.has_value());
  const NamedEffect* modele = table->Find("modele");
  REQUIRE(modele != nullptr);
  CHECK(modele->file.empty());
  const NamedEffect* record = table->Find("maigre");
  REQUIRE(record != nullptr);
  CHECK(record->file == "seul.str");
  CHECK(record->sound.empty());
  CHECK(record->quake_delay_ticks == -1);
  CHECK(record->start_delay_ms == 0);
  CHECK(record->offset_y == 0.0F);
  CHECK_FALSE(record->is_infinite);
}

TEST_CASE("Effets nommés : un chemin coréen redevient ses octets CP949", "[vfs][named_effects]") {
  // Le chemin est un nom d'archive : le VFS le cherche en CP949.
  const auto table = NamedEffectTable::Parse(
      "version: 1\n"
      "effects:\n"
      "  coreen: {file: \"이펙트\\\\a.str\"}\n");
  REQUIRE(table.has_value());
  const NamedEffect* record = table->Find("coreen");
  REQUIRE(record != nullptr);
  CHECK(record->file == "\xC0\xCC\xC6\xE5\xC6\xAE\\a.str");
}

TEST_CASE("Effets nommés : une table qui n'est pas celle-là est refusée", "[vfs][named_effects]") {
  SECTION("ce n'est pas du YAML") {
    const auto table = NamedEffectTable::Parse("version: [1\n");
    REQUIRE_FALSE(table.has_value());
    CHECK(table.error().code == ErrorCode::kCorruptData);
  }
  SECTION("la version n'est pas gérée") {
    const auto table = NamedEffectTable::Parse("version: 2\neffects:\n  a: {}\n");
    REQUIRE_FALSE(table.has_value());
  }
  SECTION("la section manque") {
    const auto table = NamedEffectTable::Parse("version: 1\nautre: 1\n");
    REQUIRE_FALSE(table.has_value());
  }
  SECTION("une fiche n'est pas une table") {
    const auto table = NamedEffectTable::Parse("version: 1\neffects:\n  pas_une_fiche: 1\n");
    REQUIRE_FALSE(table.has_value());
    CHECK(table.error().code == ErrorCode::kCorruptData);
  }
  SECTION("un champ est inconnu") {
    // Une faute de frappe prendrait sinon le défaut sans rien dire.
    const auto table = NamedEffectTable::Parse("version: 1\neffects:\n  a: {ofset_y: 3.0}\n");
    REQUIRE_FALSE(table.has_value());
  }
  SECTION("un délai déborde de 32 bits") {
    const auto table =
        NamedEffectTable::Parse("version: 1\neffects:\n  a: {start_delay_ms: 2147483648}\n");
    REQUIRE_FALSE(table.has_value());
  }
  SECTION("la table est vide") {
    const auto table = NamedEffectTable::Parse("version: 1\neffects: {}\n");
    REQUIRE_FALSE(table.has_value());
    CHECK(table.error().code == ErrorCode::kCorruptData);
  }
}

TEST_CASE("Effets nommés : la table se lit par le VFS, et son absence se dit",
          "[vfs][named_effects]") {
  TempDirectory client;
  client.WriteText("data/marqueur.txt", "");
  {
    auto vfs = Vfs::Mount({.root = client.path()});
    REQUIRE(vfs.has_value());
    const auto absent = ReadNamedEffects(*vfs);
    REQUIRE_FALSE(absent.has_value());
    CHECK(absent.error().code == ErrorCode::kNotFound);
  }
  client.WriteText("data/yaml_files/named_effects.yml", kTwoEntries);
  auto vfs = Vfs::Mount({.root = client.path()});
  REQUIRE(vfs.has_value());
  const auto table = ReadNamedEffects(*vfs);
  REQUIRE(table.has_value());
  CHECK(table->entries().size() == 2);
}
