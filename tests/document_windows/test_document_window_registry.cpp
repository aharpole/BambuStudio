// Coverage for the bookkeeping behind "one app instance, several open documents".
//
// GUI_App layers side effects on top of these operations (re-pointing plater_,
// preset_bundle and the tab lists at the active document), so getting the
// ordering wrong here is what leaves those globals aimed at a destroyed window.

#include <catch2/catch.hpp>

#include "slic3r/GUI/DocumentWindowRegistry.hpp"

using Slic3r::GUI::DocumentWindowRegistry;

namespace {

// Stand-in for MainFrame: the registry only ever stores and compares pointers.
struct FakeWindow
{
    explicit FakeWindow(const char *n) : name(n) {}
    const char *name;
};

using Registry = DocumentWindowRegistry<FakeWindow>;

} // namespace

TEST_CASE("A fresh registry has no windows and no active document", "[DocumentWindows]")
{
    Registry registry;

    REQUIRE(registry.count() == 0);
    REQUIRE(registry.empty());
    REQUIRE(registry.active() == nullptr);
}

TEST_CASE("Registering a window adds it once", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");

    registry.add(&a);
    registry.add(&a);

    REQUIRE(registry.count() == 1);
    REQUIRE(registry.contains(&a));
    // Registering does not activate: GUI_App registers a frame while it is still
    // being built and activates it only once it is usable.
    REQUIRE(registry.active() == nullptr);
}

TEST_CASE("Null windows are ignored", "[DocumentWindows]")
{
    Registry registry;

    registry.add(nullptr);
    registry.activate(nullptr);

    REQUIRE(registry.count() == 0);
    REQUIRE(registry.active() == nullptr);
}

TEST_CASE("Activating registers the window and makes it active", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");
    FakeWindow b("b");

    registry.activate(&a);
    REQUIRE(registry.count() == 1);
    REQUIRE(registry.active() == &a);

    // A window opened by MacOpenFiles is activated without a prior add().
    registry.activate(&b);
    REQUIRE(registry.count() == 2);
    REQUIRE(registry.active() == &b);

    // Re-activating an already registered window does not duplicate it.
    registry.activate(&a);
    REQUIRE(registry.count() == 2);
    REQUIRE(registry.active() == &a);
}

TEST_CASE("Registration order is preserved", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");
    FakeWindow b("b");
    FakeWindow c("c");

    registry.add(&a);
    registry.add(&b);
    registry.add(&c);
    registry.add(&a); // duplicate must not move a to the back

    REQUIRE(registry.windows() == std::vector<FakeWindow *>{ &a, &b, &c });
}

TEST_CASE("Closing the active window promotes the most recent survivor", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");
    FakeWindow b("b");
    FakeWindow c("c");

    registry.add(&a);
    registry.add(&b);
    registry.activate(&c);

    REQUIRE(registry.close(&c));
    REQUIRE(registry.count() == 2);
    REQUIRE_FALSE(registry.contains(&c));
    REQUIRE(registry.active() == &b);
}

TEST_CASE("Closing a background window leaves the active document alone", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");
    FakeWindow b("b");

    registry.add(&a);
    registry.activate(&b);

    // No hand-over needed, so GUI_App must not re-point anything.
    REQUIRE_FALSE(registry.close(&a));
    REQUIRE(registry.active() == &b);
    REQUIRE(registry.count() == 1);
}

TEST_CASE("Closing an unregistered window is a no-op", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");
    FakeWindow stranger("stranger");

    registry.activate(&a);

    REQUIRE_FALSE(registry.close(&stranger));
    REQUIRE_FALSE(registry.close(nullptr));
    REQUIRE(registry.count() == 1);
    REQUIRE(registry.active() == &a);
}

TEST_CASE("Closing the same window twice does not disturb the survivor", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");
    FakeWindow b("b");

    registry.add(&a);
    registry.activate(&b);

    REQUIRE(registry.close(&b));
    REQUIRE(registry.active() == &a);

    // A frame can reach close() from both the close handler and the destructor.
    REQUIRE_FALSE(registry.close(&b));
    REQUIRE(registry.active() == &a);
    REQUIRE(registry.count() == 1);
}

TEST_CASE("Closing the last window clears the active document", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");

    registry.activate(&a);

    REQUIRE(registry.close(&a));
    REQUIRE(registry.empty());
    REQUIRE(registry.active() == nullptr);
}

TEST_CASE("Closing every window in turn always leaves a valid active document", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");
    FakeWindow b("b");
    FakeWindow c("c");

    registry.add(&a);
    registry.add(&b);
    registry.activate(&c);

    while (registry.count() > 0) {
        FakeWindow *victim = registry.active() != nullptr ? registry.active() : registry.windows().back();
        registry.close(victim);
        if (registry.count() > 0)
            REQUIRE(registry.contains(registry.active()));
    }

    REQUIRE(registry.active() == nullptr);
}

TEST_CASE("Forgetting a window does not promote a survivor", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");
    FakeWindow b("b");

    registry.add(&a);
    registry.activate(&b);

    // ~MainFrame runs while the frame is being torn down; reaching into a sibling
    // window from there is not safe, so no hand-over may happen.
    REQUIRE(registry.forget(&b));
    REQUIRE(registry.count() == 1);
    REQUIRE(registry.contains(&a));
    REQUIRE(registry.active() == nullptr);
}

TEST_CASE("Forgetting a background window keeps the active document", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");
    FakeWindow b("b");

    registry.add(&a);
    registry.activate(&b);

    REQUIRE_FALSE(registry.forget(&a));
    REQUIRE(registry.active() == &b);
    REQUIRE(registry.count() == 1);
}

TEST_CASE("Forgetting after closing still reports the window as gone", "[DocumentWindows]")
{
    Registry   registry;
    FakeWindow a("a");
    FakeWindow b("b");

    registry.add(&a);
    registry.activate(&b);

    registry.close(&b);      // close handler
    REQUIRE(registry.active() == &a);

    REQUIRE_FALSE(registry.forget(&b)); // destructor, a moment later
    REQUIRE(registry.count() == 1);
    REQUIRE(registry.active() == &a);
}

TEST_CASE("Recreating the GUI hands over without ever losing the active document", "[DocumentWindows]")
{
    // GUI_App::recreate_GUI registers the replacement frame, closes the old one and
    // then activates the replacement. The old frame must never be promoted back.
    Registry   registry;
    FakeWindow other("other");
    FakeWindow old_frame("old");
    FakeWindow new_frame("new");

    registry.add(&other);
    registry.activate(&old_frame);

    registry.add(&new_frame);
    registry.close(&old_frame);
    registry.activate(&new_frame);

    REQUIRE(registry.count() == 2);
    REQUIRE_FALSE(registry.contains(&old_frame));
    REQUIRE(registry.contains(&other));
    REQUIRE(registry.active() == &new_frame);
}

TEST_CASE("DocumentWindowRegistry: where to point after a temporary redirection", "[DocumentWindows]")
{
    FakeWindow a("a"), b("b"), c("c");
    DocumentWindowRegistry<FakeWindow> windows;
    windows.add(&a);
    windows.add(&b);
    windows.add(&c);
    windows.activate(&b);

    SECTION("back to the window from before") { REQUIRE(windows.after_scope(&b, &b) == &b); }

    SECTION("a nested redirection returns to the outer one, not to the active window")
    {
        REQUIRE(windows.after_scope(&a, &b) == &a);
    }

    SECTION("the user switched windows meanwhile")
    {
        windows.activate(&c);
        REQUIRE(windows.after_scope(&b, &b) == &c);
    }

    SECTION("the window from before was closed meanwhile")
    {
        windows.close(&b);
        REQUIRE(windows.after_scope(&b, &b) == &c);
        windows.close(&a);
        REQUIRE(windows.after_scope(&a, &c) == &c);
    }

    SECTION("nothing is left")
    {
        windows.close(&a);
        windows.close(&b);
        windows.close(&c);
        REQUIRE(windows.after_scope(&b, &b) == nullptr);
    }
}
