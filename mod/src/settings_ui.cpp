// The "DualSense" page in the game's Settings (Settings > Controls > Controller > DualSense) - the LML part
// of the mod adds the page (tools/rpf8/build_dualsense_page.py). Each row is one of the game's own option
// steppers bound to ScriptDatastoreRoot.DualSenseSettings.<row id>; the UI changes "value" itself (two-way
// binding), because no script runs while the pause menu is open. So: keep that data store filled with the ini
// values while the game runs, and when the menu is gone, save whatever the page changed.
// Script thread only (called from World::tick).
#include "settings_ui.h"

#include "config.h"
#include "core.h"
#include "log.h"
#include "natives.h"
#include "settings_menu.h"

#include <string>
#include <vector>

namespace dsr2 {

using namespace nat;

namespace {

struct PageRow {
    const MenuEntry* entry;
    Hash store;                          // its data container
    int shown;                           // the option index we last put in / read from the store
};

struct Page {
    Hash root = 0;
    std::vector<PageRow> rows;
    bool need_verify = false;
    double last_try = -10.0;
};

Page& ui_page() {
    static auto* p = new Page();
    return *p;
}

bool store_healthy(const Page& p) {
    if (!p.root || !DATABINDING_IS_ENTRY_VALID(p.root) || p.rows.empty()) return false;
    if (DATABINDING_READ_INT_FROM_PARENT(p.root, "ready") != 1) return false;
    for (const PageRow& r : p.rows)
        if (!r.store || !DATABINDING_IS_ENTRY_VALID(r.store)) return false;
    return true;
}

void create_store(double now) {
    Page& p = ui_page();
    p.last_try = now;
    Hash root = DATABINDING_ADD_DATA_CONTAINER_FROM_PATH("", "DualSenseSettings");
    if (!root) {
        Hash existing = DATABINDING_GET_DATA_CONTAINER_FROM_PATH("DualSenseSettings");
        if (existing && DATABINDING_IS_ENTRY_VALID(existing)) {
            DATABINDING_REMOVE_DATA_ENTRY(existing);
            root = DATABINDING_ADD_DATA_CONTAINER_FROM_PATH("", "DualSenseSettings");
        }
    }
    p.root = root;
    p.rows.clear();
    if (!p.root) return;
    int failed_containers = 0, failed_arrays = 0;
    for (const MenuEntry& e : SettingsMenu::entries()) {
        if (e.kind == MenuEntry::Header) continue;
        // the data context of the row's stepper: value (two-way), prompt, enabled, visible, and
        //   levels  (our percent stepper = the game's list_item_int_stepper): minimum, maximum, step
        //   others  (list_item_option_stepper): options = text labels, value = index
        Hash h = DATABINDING_ADD_DATA_CONTAINER(p.root, e.id);
        if (!h) { ++failed_containers; continue; }
        int v = SettingsMenu::page_value(e, config());
        if (e.kind == MenuEntry::Number) {
            DATABINDING_ADD_DATA_INT(h, "minimum", 0);
            DATABINDING_ADD_DATA_INT(h, "maximum", SettingsMenu::page_max(e));
            DATABINDING_ADD_DATA_INT(h, "step", SettingsMenu::kPercentStep);
        } else {
            Hash options = DATABINDING_ADD_HASH_ARRAY(h, "options");
            if (options) {
                for (const std::string& label : SettingsMenu::option_labels(e))
                    DATABINDING_INSERT_HASH_TO_ARRAY(options, joaat(label.c_str()), -1);
            } else {
                ++failed_arrays;
            }
        }
        DATABINDING_ADD_DATA_INT(h, "value", v);
        DATABINDING_ADD_DATA_STRING(h, "prompt", "");
        DATABINDING_ADD_DATA_BOOL(h, "enabled", true);
        DATABINDING_ADD_DATA_BOOL(h, "visible", true);
        p.rows.push_back({&e, h, v});
    }
    if (failed_containers || failed_arrays) {
        LOGW("settings page: databinding allocation incomplete (containers failed: %d, hash arrays failed: %d)",
             failed_containers, failed_arrays);
    }
    // the "DualSense" row in Settings > Controls shows only while this is 1 (controls.ymt,
    // uiConditionCheckGenericDatastoreInt) - i.e. once the page has its values (not on the title screen)
    DATABINDING_ADD_DATA_INT(p.root, "ready", 1);
    LOGI("settings page: data store ready (0x%08X, %zu rows)", p.root, p.rows.size());
}

}  // namespace

void settings_ui_mark_dirty() { ui_page().need_verify = true; }

void settings_ui_tick(double now) {
    Page& p = ui_page();
    bool valid = p.need_verify ? store_healthy(p) : (p.root && DATABINDING_IS_ENTRY_VALID(p.root));
    p.need_verify = false;
    // a row the game dropped (while the root stayed) would be skipped for good - the page then shows nothing
    // of the ini. Build the whole store again (at most once every 0.5 s, in case the game keeps dropping it).
    if (valid) {
        for (const PageRow& r : p.rows) {
            if (!r.store || !DATABINDING_IS_ENTRY_VALID(r.store)) {
                valid = false;
                break;
            }
        }
    }
    if (!valid) {
        if (now - p.last_try < 0.5) return;
        if (p.root) {
            LOGI("settings page: data store invalidated - rebuilding");
            if (DATABINDING_IS_ENTRY_VALID(p.root)) DATABINDING_REMOVE_DATA_ENTRY(p.root);
        }
        p.root = 0;
        p.rows.clear();
        create_store(now);
        return;
    }
    std::vector<std::tuple<std::string, std::string, std::string>> updates;
    for (PageRow& r : p.rows) {
        const MenuEntry& e = *r.entry;
        int v = DATABINDING_READ_INT_FROM_PARENT(r.store, "value");
        if (v != r.shown) {                                   // the page changed it while the menu was open
            std::string val = SettingsMenu::page_ini(e, v);
            if (!val.empty()) {
                updates.emplace_back(e.section, e.key, val);
                LOGI("settings page: %s.%s = %s", e.section, e.key, val.c_str());
            }
            r.shown = v;
            continue;
        }
        int want = SettingsMenu::page_value(e, config());  // the ini changed elsewhere (edited, F9)
        if (want != v) {
            DATABINDING_WRITE_DATA_INT_FROM_PARENT(r.store, "value", want);
            r.shown = want;
        }
    }
    if (!updates.empty()) {
        if (config().set_many(updates)) core().request_reload();
    }
}

}  // namespace dsr2
