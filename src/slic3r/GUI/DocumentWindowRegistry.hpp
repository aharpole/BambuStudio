#ifndef slic3r_DocumentWindowRegistry_hpp_
#define slic3r_DocumentWindowRegistry_hpp_

#include <algorithm>
#include <cstddef>
#include <vector>

namespace Slic3r {
namespace GUI {

// Bookkeeping for the set of open document windows and which one is active.
//
// This is deliberately free of any wxWidgets or libslic3r dependency so the
// ordering and lifetime rules that the multi-document code relies on can be
// exercised directly; GUI_App owns one of these and layers the side effects
// (re-pointing plater/preset bundle/tab lists) on top.
template<class Window>
class DocumentWindowRegistry
{
public:
    const std::vector<Window *> &windows() const { return m_windows; }
    size_t                       count() const { return m_windows.size(); }
    bool                         empty() const { return m_windows.empty(); }
    Window *                     active() const { return m_active; }

    bool contains(const Window *window) const
    {
        return std::find(m_windows.begin(), m_windows.end(), window) != m_windows.end();
    }

    // Append the window unless it is already registered. Null is ignored.
    void add(Window *window)
    {
        if (window != nullptr && !contains(window))
            m_windows.push_back(window);
    }

    // Register the window if needed and make it the active document.
    void activate(Window *window)
    {
        if (window == nullptr)
            return;
        add(window);
        m_active = window;
    }

    // Remove the window. If it was the active one, the most recently registered
    // survivor takes over; when nothing is left there is no active window.
    // Returns true when the active window changed as a result.
    bool close(Window *window)
    {
        auto it = std::find(m_windows.begin(), m_windows.end(), window);
        if (it == m_windows.end())
            return false;

        m_windows.erase(it);
        if (m_active != window)
            return false;

        m_active = m_windows.empty() ? nullptr : m_windows.back();
        return true;
    }

    // Remove the window without promoting a survivor. Used while a window is
    // being destroyed, where touching a sibling would not be safe.
    // Returns true when the window had been the active one.
    bool forget(Window *window)
    {
        auto it = std::find(m_windows.begin(), m_windows.end(), window);
        if (it != m_windows.end())
            m_windows.erase(it);

        if (m_active != window)
            return false;
        m_active = nullptr;
        return true;
    }

    // Which window the application should point at once code that temporarily redirected it is
    // done. Normally the one from before, which need not be the active one as redirections nest.
    // If a dialog was open meanwhile, the user may have switched or closed windows: then the
    // active one.
    Window *after_scope(Window *previous, const Window *active_before) const
    {
        return m_active == active_before && contains(previous) ? previous : m_active;
    }

private:
    std::vector<Window *> m_windows;
    Window *              m_active{ nullptr };
};

// Per-document-window table of preset/model tabs.
//
// The application used to keep these in flat global vectors and index them
// positionally (model_tabs_list[2] for the layer tab), which reads out of
// bounds whenever a document has not created every tab yet. Lookups here are
// always bounds checked and return nullptr instead.
template<class Tab, class TabType>
class DocumentTabTable
{
public:
    const std::vector<Tab *> &tabs() const { return m_tabs; }
    const std::vector<Tab *> &model_tabs() const { return m_model_tabs; }
    Tab *                     plate_tab() const { return m_plate_tab; }

    // Append a preset tab unless it is already registered. Null is ignored.
    void register_tab(Tab *tab)
    {
        if (tab != nullptr && std::find(m_tabs.begin(), m_tabs.end(), tab) == m_tabs.end())
            m_tabs.push_back(tab);
    }

    // Drop a preset tab, wherever it sits in the list. Tabs that turn out to be
    // plate or model tabs are registered first and moved out afterwards.
    void unregister_tab(Tab *tab)
    {
        m_tabs.erase(std::remove(m_tabs.begin(), m_tabs.end(), tab), m_tabs.end());
    }

    void register_model_tab(Tab *tab)
    {
        if (tab != nullptr)
            m_model_tabs.push_back(tab);
    }

    void set_plate_tab(Tab *tab) { m_plate_tab = tab; }

    // The preset tab of the given type, or nullptr if this document has none.
    Tab *get_tab(TabType type) const
    {
        for (Tab *tab : m_tabs)
            if (tab != nullptr && tab->type() == type)
                return tab;
        return nullptr;
    }

    // Object (part == false) or part (part == true) model tab, or nullptr.
    Tab *get_model_tab(bool part) const { return model_tab_at(part ? 1 : 0); }

    // Layer model tab, or nullptr.
    Tab *get_layer_tab() const { return model_tab_at(2); }

private:
    Tab *model_tab_at(size_t index) const { return index < m_model_tabs.size() ? m_model_tabs[index] : nullptr; }

    std::vector<Tab *> m_tabs;
    std::vector<Tab *> m_model_tabs;
    Tab *              m_plate_tab{ nullptr };
};

} // namespace GUI
} // namespace Slic3r

#endif // slic3r_DocumentWindowRegistry_hpp_
