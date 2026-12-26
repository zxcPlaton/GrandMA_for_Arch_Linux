#pragma once
#include "gma2port/ui.hpp"
#include "gma2port/console.hpp"
#include <algorithm>
#include <cctype>
#include <limits>

namespace gma2port {

// A newly created sheet should inherit its per-type saved defaults automatically.
// This also initializes the real rendering controls, not just the dialog values.
inline void initialize_sheet_window(SessionState& session, std::size_t cell, SheetKind kind) {
    auto& options = session.sheet_options[cell];
    options.reset(kind);
    if (options.load_from_default())
        apply_sheet_options_to_session(session, kind, options);
}

inline void set_desk_page(SessionState& session, Command::PageTarget target, std::size_t page) {
    using PT = Command::PageTarget;
    if (target == PT::Both || session.link_fader_button_page) {
        session.fader_page = page;
        session.button_page = page;
    } else if (target == PT::Fader)
        session.fader_page = page;
    else
        session.button_page = page;
}

inline void step_desk_page(SessionState& session, Command::PageTarget target, int delta) {
    const auto page = target == Command::PageTarget::Button
                        ? session.button_page : session.fader_page;
    constexpr auto max_page_zero = static_cast<std::size_t>(std::numeric_limits<int>::max() - 1);
    set_desk_page(session, target, delta < 0 ? (page ? page - 1 : 0)
                                            : (page < max_page_zero ? page + 1 : page));
}

inline void sync_patch_layers(SessionState& session, const PatchTable& patch) {
    if (session.patch_layers.layers.empty()) {
        std::vector<int> numbers;
        for (const auto& entry : patch.entries())
            numbers.push_back(entry.fixture);
        session.patch_layers = patch_layers_from(numbers);
        return;
    }
    auto& layers = session.patch_layers;
    if (layers.active >= layers.layers.size())
        layers.active = 0;
    for (auto& layer : layers.layers)
        layer.fixtures.erase(std::remove_if(layer.fixtures.begin(), layer.fixtures.end(),
            [&](int fixture) { return !patch.find(fixture); }), layer.fixtures.end());
    for (const auto& entry : patch.entries()) {
        const bool present = std::any_of(layers.layers.begin(), layers.layers.end(),
            [&](const PatchLayer& layer) {
                return std::find(layer.fixtures.begin(), layer.fixtures.end(), entry.fixture) !=
                       layer.fixtures.end();
            });
        if (!present)
            layers.layers[layers.active].fixtures.push_back(entry.fixture);
    }
}

// One dispatch path for the real command prompt and the deterministic harness.
inline Programmer::Result dispatch_command(const Command& cmd, SessionState& session,
                                           Console& console, Programmer& programmer) {
    Programmer::Result applied;
    if (!cmd.error.empty() && cmd.kind != CommandKind::Incomplete) {
        applied = {false, cmd.error};
        session.set_response(applied.message, applied.ok);
        return applied;
    }
    // `Edit Fixture N` (§B2): the Edit Fixture pop-up is a WINDOW, so the screen opens it and
    // says which fixtures it is for.
    if (cmd.kind == CommandKind::Edit) {
      const auto nums = cmd.target.numbers();
      if (cmd.target.kind != ObjectKind::Fixture) {
        applied.ok = false;
        applied.message = "Edit: this object's typed editor is unavailable; use its own pool editor where offered";
      } else if (nums.empty()) {
        applied.ok = false;
        applied.message = "Edit Fixture needs a number";
      } else {
        session.edit_fixture = nums.front();
        applied.ok = true;
        applied.message = "Edit Fixture " + std::to_string(nums.front()) +
                          ": modules and attributes";
      }
    }
    else if (cmd.kind == CommandKind::View) {
      session.view = cmd.view == Command::View::Setup
                         ? SessionState::View::Setup
                         : SessionState::View::Cues;
      session.setup_type_filter_edit = false;
      if (session.view == SessionState::View::Setup) {
        session.setup_tab = SessionState::SetupTab::Patch;
        session.setup_bar_item = -1;
        sync_patch_layers(session, console.patch());
      }
      applied.ok = true;
      applied.message = session.view == SessionState::View::Setup
                            ? "Setup: patch and fixture types"
                            : "Cues: show browser";
    }
    else if (cmd.kind == CommandKind::Page) {
      const bool link = session.link_fader_button_page;
      const std::size_t want =
          cmd.page_number < 1 ? 0 : static_cast<std::size_t>(cmd.page_number - 1);
      if (cmd.page_number < 1) {
        applied.ok = true;
        applied.message = "Page " + std::to_string(session.fader_page + 1) + " (fader), " +
                          std::to_string(session.button_page + 1) + " (button)" +
                          (link ? ", linked" : ", independent");
      } else {
        set_desk_page(session, cmd.page_target, want);
        applied.ok = true;
        applied.message = "Page " + std::to_string(cmd.page_number);
      }
    }
    else if (cmd.kind == CommandKind::Window) {
      const auto cell = static_cast<std::size_t>(cmd.window_cell - 1);
      if (cmd.window_cell < 1 || cell >= SessionState::kWindowCells) {
        applied.ok = false;
        applied.message =
            "Window: cell " + std::to_string(cmd.window_cell) + " is outside 1.." +
            std::to_string(SessionState::kWindowCells);
      } else if (cmd.window_type.empty()) {
        session.focus_window = cell;
        applied.ok = true;
        applied.message = "Window " + std::to_string(cmd.window_cell) + " focused";
      } else {
        SessionState::WindowType type;
        if (!Ui::window_type_from_name(cmd.window_type, type)) {
          applied.ok = false;
          const char* why = Ui::window_type_refusal(cmd.window_type);
          applied.message = why != nullptr
                                ? std::string("Window: ") + why
                                : "Window: unknown type '" + cmd.window_type + "'";
        } else {
          session.windows[cell] = type;
          session.reset_window_aux(cell);
          session.focus_window = cell;
          {
            SheetKind sk_new;
            if (sheet_kind_of_window(static_cast<int>(type), sk_new))
              initialize_sheet_window(session, cell, sk_new);
          }
          if (type == SessionState::WindowType::Pool) {
            std::string s = cmd.window_type;
            for (char& c : s)
              c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            PoolKind kind;
            if (pool_kind_from_name(s, kind)) {
              session.window_pool_kind[cell] = kind;
              session.pool_kind = base_pool_kind(kind);
              session.window_pool_scroll[cell] = 0;
              session.window_pool_selected[cell] = -1;
            }
          }
          applied.ok = true;
          applied.message = "Window " + std::to_string(cmd.window_cell) + " = " +
                            Ui::window_type_name(static_cast<std::size_t>(type));
        }
      }
    }
    else {
        if (cmd.kind == CommandKind::Patch &&
            session.view == SessionState::View::Setup &&
            session.setup_tab == SessionState::SetupTab::Schedule &&
            session.patch_mode == PatchMode::Live &&
            (!cmd.target.ranges.empty() &&
             (!console.patch().find(cmd.target.ranges.front().from) ||
              !cmd.patch_type.empty() || cmd.patch_has_footprint))) {
            applied = {false, "Patch only (Live): only existing fixture address edits are supported"};
            session.set_response(applied.message, applied.ok);
            return applied;
        }
        if(cmd.kind==CommandKind::Store&&cmd.preset_scope!=PresetScope::Legacy&&!console.source_show().empty()){
            applied={false,"Explicit scoped presets require an independent show"};
            session.set_response(applied.message,applied.ok);return applied;
        }
        applied = console.apply_programmer(cmd,programmer);
        const auto cr = console.apply(cmd, programmer);
        if (!cr.message.empty()) {
            if (cr.ok && !applied.ok)
                programmer.clear_last_message();
            applied = {cr.ok, cr.message};
        }
        if (applied.ok && cmd.kind == CommandKind::Patch)
            sync_patch_layers(session, console.patch());
        if (applied.ok && cmd.kind == CommandKind::Load) {
            session.patch_layers = {};
            sync_patch_layers(session, console.patch());
        }
        if (applied.ok && cmd.kind == CommandKind::Select &&
            cmd.target.kind == ObjectKind::Executor && !cmd.target.ranges.empty()) {
            const int n = cmd.target.ranges.front().from;
            if(session.executors) {
                const auto idx=session.executors->command_slot(n);
                if(idx<session.executors->size()&&console.select_executor_slot(idx))
                    session.selected_executor=static_cast<int>(idx);
            }
        }
    }
    session.preview_on = console.preview_edit();
    session.highlight_on = console.highlight_on();
    session.grand_master = static_cast<int>(console.master() * 100.0 + 0.5);
    session.set_response(applied.message, applied.ok);
    return applied;
}
} // namespace gma2port
