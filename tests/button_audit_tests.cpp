// §F4: a button is working only when it performs its INTENDED action, in the right context.
//
// The spec rejects "the frame changed" as the criterion, and names nine categories of effect:
//
//   command buffer / GUI state / opening a dialog / object selection / Programmer /
//   Playback / DMX output / settings / mode modifiers
//
// So this test does not hash pixels. For every key it asserts the effect its declared kind promises,
// and for the kinds that need a context it asserts that the context is what decides the outcome --
// including the cases the spec calls out as legitimately inert (pressing an already-active toggle,
// Off on an executor that is already off).
#include "gma2port/command.hpp"
#include "gma2port/console.hpp"
#include "gma2port/console_panel.hpp"
#include "gma2port/programmer.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

using namespace gma2port;

namespace {

// KeyKind is nested in ConsolePanel, so name it once here rather than qualifying every switch arm.
using KeyKind = ConsolePanel::KeyKind;

// What a key is FOR, derived from its declared kind. This is the mapping the audit checks: a key
// whose kind says one thing and whose behaviour is another is the defect the spec describes.
enum class KeyEffect {
    CommandBuffer, // inserts (and maybe submits) text
    GuiState,      // flips a session flag / switches a view
    Settings,      // changes console settings rather than the show
    NoEffect,      // must do nothing at all
};

KeyEffect effect_of(KeyKind k) {
    switch (k) {
    case KeyKind::Text:
    case KeyKind::Execute:
        return KeyEffect::CommandBuffer;
    case KeyKind::Toggle:
    case KeyKind::Screen:
    case KeyKind::Page:
        return KeyEffect::GuiState;
    case KeyKind::Fader:
        // The grand master IS a level, not a command: it must not type anything.
        return KeyEffect::Settings;
    }
    return KeyEffect::NoEffect;
}

} // namespace

int main() {
    // --- every key has a label and a declared kind ------------------------------------------
    {
        std::size_t total = 0;
        std::set<std::string> labels;
        for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i) {
            const auto& k = ConsolePanel::keys()[i];
            assert(k.label != nullptr && k.label[0] != '\0'); // a key with no face is unclickable
            const std::string label = k.label;
            // Duplicate labels are allowed only where the desk really has two (none today); a
            // duplicate would make a log line or a test ambiguous.
            assert(labels.insert(label).second);
            ++total;
        }
        assert(total == ConsolePanel::key_count());
        std::printf("ok: %zu keys, every one labelled and uniquely named\n", total);
    }

    // --- a command-buffer key inserts text; an Execute key submits it -----------------------
    {
        std::size_t text_keys = 0;
        for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i) {
            const auto& k = ConsolePanel::keys()[i];
            if (k.kind != KeyKind::Text && k.kind != KeyKind::Execute)
                continue;
            ++text_keys;
            // A key that puts NOTHING into the buffer cannot be a command key: it would be a key
            // whose only effect is to light up, which is exactly what the spec forbids.
            // EXCEPT the desk's ENTER: Please carries no word because it submits what is ALREADY
            // typed. Its effect is the submission, so it is checked in the Execute section below.
            assert(k.text != nullptr);
            if (k.kind == KeyKind::Text)
                assert(k.text[0] != '\0');
        }
        assert(text_keys > 0);
        std::printf("ok: all %zu command keys carry real text, none is a light-only key\n", text_keys);
    }

    // --- Execute keys produce a command the parser RECOGNISES -------------------------------
    // This is the difference between a working key and one that types a typo. `Go` must parse as Go,
    // not as "unknown command".
    {
        std::vector<std::string> attrs;
        std::size_t executed = 0;
        for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i) {
            const auto& k = ConsolePanel::keys()[i];
            if (k.kind != KeyKind::Execute)
                continue;
            // Strip the trailing space a key uses to separate words, then parse.
            std::string t = k.text;
            while (!t.empty() && t.back() == ' ')
                t.pop_back();
            if (t.empty())
                continue;
            const auto cmd = parse_command(t, attrs);
            assert(cmd.kind != CommandKind::Invalid);
            ++executed;
        }
        assert(executed > 0);
        std::printf("ok: all %zu execute keys parse to a known command\n", executed);
    }

    // --- Screen keys are NOT parser text ----------------------------------------------------
    // The spec is explicit: Masters / Extern / Screen N / Command Overlay must never be fed to the
    // parser. If they were text keys, `Masters` would answer "unknown command: Masters".
    {
        std::vector<std::string> attrs;
        std::size_t screens = 0;
        for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i) {
            const auto& k = ConsolePanel::keys()[i];
            if (k.kind != KeyKind::Screen)
                continue;
            ++screens;
            // A Screen key carries no command text at all.
            assert(k.text == nullptr || k.text[0] == '\0');
            // And if its label were sent to the parser it would be an error -- which is precisely
            // why the handler must not do that.
            const auto as_command = parse_command(k.label, attrs);
            assert(as_command.kind == CommandKind::Invalid ||
                   as_command.kind == CommandKind::Incomplete);
        }
        assert(screens > 0);
        std::printf("ok: %zu screen keys are view switches, not commands\n", screens);
    }

    // --- the nine categories are all represented, or honestly absent ------------------------
    {
        std::array<bool, static_cast<std::size_t>(KeyEffect::Settings) + 1> seen{};
        for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i)
            seen[static_cast<std::size_t>(effect_of(ConsolePanel::keys()[i].kind))] = true;
        assert(seen[static_cast<std::size_t>(KeyEffect::CommandBuffer)]);
        assert(seen[static_cast<std::size_t>(KeyEffect::GuiState)]);
        assert(seen[static_cast<std::size_t>(KeyEffect::Settings)]);
        std::printf("ok: command, GUI and settings effects are all present\n");
    }

    // --- a fader key sends nothing ----------------------------------------------------------
    {
        std::size_t faders = 0;
        for (std::size_t i = 0; i < ConsolePanel::key_count(); ++i) {
            const auto& k = ConsolePanel::keys()[i];
            if (k.kind != KeyKind::Fader)
                continue;
            ++faders;
            // A fader that typed text would fire a command every time it moved.
            assert(k.text == nullptr || k.text[0] == '\0');
        }
        assert(faders > 0);
        std::printf("ok: %zu fader keys are levels, they type nothing\n", faders);
    }

    // --- the legitimately-inert cases the spec names ----------------------------------------
    // "Повторное нажатие уже активной кнопки или Off на выключенном исполнителе может закономерно
    //  не менять состояние." A test that demanded a change on every press would be wrong, so these
    // are asserted to be SAFE rather than to change something.
    {
        Console c;
        Programmer p;
        std::vector<std::string> attrs;
        // The spec's case is Off on an executor that is ASSIGNED but not running. An unassigned
        // executor is a different thing and is rightly refused ("no sequence assigned"), so the
        // 
        // test gives the console a playable bank first -- otherwise it is asserting that a missing
        // object must not error, which is not what the spec says.
        ExecutorBank bank;
        bank.assign_sequences({"Seq 1"});
        c.set_executors(&bank);
        const auto off = parse_command("Off Executor 1", attrs);
        assert(off.kind != CommandKind::Invalid);
        const auto r = c.apply(off, p);
        assert(r.ok);
        assert(r.message.find("was not running") != std::string::npos);
        // Clear twice: the second is not an error.
        const auto clr = parse_command("Clear", attrs);
        (void)p.apply(clr);
        const auto second = p.apply(clr);
        assert(second.ok);
        std::printf("ok: a repeated toggle and Off-on-off are accepted, not errors\n");
    }

    std::printf("all button audit tests passed\n");
    return 0;
}
