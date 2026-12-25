// Coverage for the per-document tab table.
//
// Before documents owned their own tabs, GUI_App kept one global vector per tab
// kind and indexed it positionally - get_layer_tab() returned model_tabs_list[2]
// unconditionally. Any document that had not created all three model tabs yet
// made that read past the end of the vector.

#include <catch2/catch.hpp>

#include "slic3r/GUI/DocumentWindowRegistry.hpp"

using Slic3r::GUI::DocumentTabTable;

namespace {

// Mirrors the Preset::Type values the tab table is keyed on.
enum class FakeType { Print, Filament, Printer, Plate, Model };

// Stand-in for Tab: the table only needs type().
struct FakeTab
{
    explicit FakeTab(FakeType t) : m_type(t) {}
    FakeType type() const { return m_type; }
    FakeType m_type;
};

using TabTable = DocumentTabTable<FakeTab, FakeType>;

} // namespace

TEST_CASE("An empty tab table reports no tabs", "[DocumentWindows][Tabs]")
{
    TabTable table;

    REQUIRE(table.tabs().empty());
    REQUIRE(table.model_tabs().empty());
    REQUIRE(table.plate_tab() == nullptr);
    REQUIRE(table.get_tab(FakeType::Print) == nullptr);
}

TEST_CASE("Preset tabs are found by type", "[DocumentWindows][Tabs]")
{
    TabTable table;
    FakeTab  print(FakeType::Print);
    FakeTab  filament(FakeType::Filament);
    FakeTab  printer(FakeType::Printer);

    table.register_tab(&print);
    table.register_tab(&filament);
    table.register_tab(&printer);

    REQUIRE(table.get_tab(FakeType::Print) == &print);
    REQUIRE(table.get_tab(FakeType::Filament) == &filament);
    REQUIRE(table.get_tab(FakeType::Printer) == &printer);
    // A type this document never created must report nothing rather than guess.
    REQUIRE(table.get_tab(FakeType::Plate) == nullptr);
}

TEST_CASE("Registering the same preset tab twice keeps one entry", "[DocumentWindows][Tabs]")
{
    // Tab's constructor registers itself, and MainFrame::add_created_tab registers
    // it again a moment later.
    TabTable table;
    FakeTab  print(FakeType::Print);

    table.register_tab(&print);
    table.register_tab(&print);

    REQUIRE(table.tabs().size() == 1);
    REQUIRE(table.get_tab(FakeType::Print) == &print);
}

TEST_CASE("Null tabs are ignored", "[DocumentWindows][Tabs]")
{
    TabTable table;

    table.register_tab(nullptr);
    table.register_model_tab(nullptr);

    REQUIRE(table.tabs().empty());
    REQUIRE(table.model_tabs().empty());
}

TEST_CASE("Unregistering removes a tab wherever it sits", "[DocumentWindows][Tabs]")
{
    // add_created_tab moves plate/model tabs out of the preset list. Removing only
    // the last element would leave a stale entry as soon as creation order changes.
    TabTable table;
    FakeTab  plate(FakeType::Plate);
    FakeTab  print(FakeType::Print);
    FakeTab  printer(FakeType::Printer);

    table.register_tab(&plate);
    table.register_tab(&print);
    table.register_tab(&printer);

    table.unregister_tab(&plate);

    REQUIRE(table.tabs() == std::vector<FakeTab *>{ &print, &printer });
    REQUIRE(table.get_tab(FakeType::Plate) == nullptr);
}

TEST_CASE("Unregistering a tab that was never registered is harmless", "[DocumentWindows][Tabs]")
{
    TabTable table;
    FakeTab  print(FakeType::Print);
    FakeTab  stranger(FakeType::Printer);

    table.register_tab(&print);
    table.unregister_tab(&stranger);
    table.unregister_tab(nullptr);

    REQUIRE(table.tabs() == std::vector<FakeTab *>{ &print });
}

TEST_CASE("The plate tab is kept out of the preset tab list", "[DocumentWindows][Tabs]")
{
    TabTable table;
    FakeTab  plate(FakeType::Plate);

    table.register_tab(&plate);
    table.unregister_tab(&plate);
    table.set_plate_tab(&plate);

    REQUIRE(table.plate_tab() == &plate);
    REQUIRE(table.tabs().empty());
}

TEST_CASE("Model tabs are addressed by role, not by raw index", "[DocumentWindows][Tabs]")
{
    TabTable table;
    FakeTab  object(FakeType::Model);
    FakeTab  part(FakeType::Model);
    FakeTab  layer(FakeType::Model);

    table.register_model_tab(&object);
    table.register_model_tab(&part);
    table.register_model_tab(&layer);

    REQUIRE(table.get_model_tab(false) == &object);
    REQUIRE(table.get_model_tab(true) == &part);
    REQUIRE(table.get_layer_tab() == &layer);
}

TEST_CASE("Model tab lookups are bounds checked", "[DocumentWindows][Tabs]")
{
    // This is the read that used to go past the end of the global vector while a
    // second document window was still creating its tabs.
    TabTable table;

    REQUIRE(table.get_model_tab(false) == nullptr);
    REQUIRE(table.get_model_tab(true) == nullptr);
    REQUIRE(table.get_layer_tab() == nullptr);

    FakeTab object(FakeType::Model);
    table.register_model_tab(&object);
    REQUIRE(table.get_model_tab(false) == &object);
    REQUIRE(table.get_model_tab(true) == nullptr);
    REQUIRE(table.get_layer_tab() == nullptr);

    FakeTab part(FakeType::Model);
    table.register_model_tab(&part);
    REQUIRE(table.get_model_tab(true) == &part);
    REQUIRE(table.get_layer_tab() == nullptr);
}

TEST_CASE("Two documents keep independent tab tables", "[DocumentWindows][Tabs]")
{
    // The point of the change: a lookup in one window must never reach the other
    // window's tabs, whichever document happens to be active.
    TabTable first;
    TabTable second;

    FakeTab first_print(FakeType::Print);
    FakeTab first_plate(FakeType::Plate);
    FakeTab first_object(FakeType::Model);

    FakeTab second_print(FakeType::Print);

    first.register_tab(&first_print);
    first.set_plate_tab(&first_plate);
    first.register_model_tab(&first_object);

    second.register_tab(&second_print);

    REQUIRE(first.get_tab(FakeType::Print) == &first_print);
    REQUIRE(second.get_tab(FakeType::Print) == &second_print);

    REQUIRE(first.plate_tab() == &first_plate);
    REQUIRE(second.plate_tab() == nullptr);

    REQUIRE(first.get_model_tab(false) == &first_object);
    REQUIRE(second.get_model_tab(false) == nullptr);
    REQUIRE(second.get_layer_tab() == nullptr);
}
