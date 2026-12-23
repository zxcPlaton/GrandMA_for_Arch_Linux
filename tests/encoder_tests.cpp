// Encoders read the PROGRAMMER, not a stored angle.
//
// The spec is explicit: "Нельзя хранить угол вращения исключительно как визуальное состояние, не
// связанное с параметрами прибора." So the test drives a real Programmer and checks the value the
// encoder reports. Three cases are the honest ones and each is covered:
//
//   no selection          -> 0, not mixed (the knob does not invent a fixture)
//   fixtures with one value -> that value
//   fixtures that disagree  -> mixed, because printing one of them would claim they agree
#include "gma2port/command.hpp"
#include "gma2port/programmer.hpp"
#include "gma2port/workspace.hpp"
#include <cassert>
#include <cstdio>

using namespace gma2port;

namespace {
const std::vector<std::string> kNoAttrs;
void run(Programmer& p, const std::string& text) {
    const auto cmd = parse_command(text, kNoAttrs);
    const auto r = p.apply(cmd);
    assert(r.ok);
}
} // namespace

int main() {
    // --- the attribute table is the console's own names, in full -------------------
    assert(std::string(Workspace::encoder_attribute(0, 0)) == "Dimmer");
    assert(std::string(Workspace::encoder_attribute(1, 0)) == "Pan");
    assert(std::string(Workspace::encoder_attribute(1, 1)) == "Tilt");
    assert(std::string(Workspace::encoder_attribute(3, 0)) == "Red");
    assert(std::string(Workspace::encoder_attribute(7, 3)) == "Prism");
    // Out of range must be empty, not a random attribute.
    assert(std::string(Workspace::encoder_attribute(8, 0)).empty());
    assert(std::string(Workspace::encoder_attribute(0, 4)).empty());
    std::printf("ok: encoder attribute table is complete and refuses out of range\n");

    // --- no selection: nothing is reported ----------------------------------------
    {
        Programmer p;
        const auto v = Workspace::encoder_view(p, 0, 0, 0);
        assert(v.value == 0);
        assert(!v.mixed);
        assert(std::string(v.attribute) == "Dimmer");
        std::printf("ok: no selection -> Dimmer reads 0 and is not mixed\n");
    }

    // --- one fixture at a level: the encoder reads it ------------------------------
    {
        Programmer p;
        run(p, "Fixture 1 At 50");
        assert(p.selection().size() == 1);
        const auto v = Workspace::encoder_view(p, 0, 0, 0);
        // 50% of 255 is 128 (rounded), which is the true DMX level behind the percentage.
        assert(v.value == 128);
        assert(!v.mixed);
        std::printf("ok: Fixture 1 At 50 -> encoder reads %d/255\n", v.value);
    }

    // --- two fixtures agreeing: one value, not mixed -------------------------------
    {
        Programmer p;
        // Thru is how the desk selects several at once; typing two separate `Fixture N At v`
        // commands REPLACES the selection, which the next block relies on.
        run(p, "Fixture 1 Thru 2 At 50");
        assert(p.selection().size() == 2);
        const auto v = Workspace::encoder_view(p, 0, 0, 0);
        assert(v.value == 128);
        assert(!v.mixed);
        std::printf("ok: two fixtures at 50 agree -> not mixed\n");
    }

    // --- two fixtures disagreeing: mixed, and the highest is reported --------------
    {
        Programmer p;
        // Select both, set both, then change ONE of them without narrowing the selection. A second
        // `Fixture 2 At 80` would REPLACE the selection with just fixture 2, so the mixed state would
        // never be reached -- the test was wrong, not the code.
        run(p, "Fixture 1 Thru 2 At 20");
        assert(p.selection().size() == 2);
        run(p, "Fixture 2 At 80");
        // Re-select both so the encoder sees both, with their now-different values.
        run(p, "Fixture 1 Thru 2");
        assert(p.selection().size() == 2);
        const auto v = Workspace::encoder_view(p, 0, 0, 0);
        assert(v.mixed);
        assert(v.value == 204); // 80% of 255
        std::printf("ok: disagreeing fixtures -> mixed, highest %d/255\n", v.value);
    }

    // --- colour reads from the attribute map, not the dimmer ----------------------
    {
        Programmer p;
        run(p, "Fixture 1 At Red Full");
        // Group 3 knob 0 is Red.
        const auto v = Workspace::encoder_view(p, 3, 0, 0);
        assert(std::string(v.attribute) == "Red");
        // Red Full is 100%, so 255.
        assert(v.value == 255);
        assert(!v.mixed);
        std::printf("ok: Fixture 1 At Red Full -> Red encoder reads %d/255\n", v.value);
    }

    // --- an attribute the fixtures do not have is not substituted -----------------
    {
        Programmer p;
        run(p, "Fixture 1 At 50");
        // Gobo is group 2. The fixture has no gobo staged, so the knob must read zero rather than
        // borrowing the dimmer's level, which is what "подменить случайным каналом" means.
        const auto v = Workspace::encoder_view(p, 2, 0, 0);
        assert(v.value == 0);
        assert(!v.mixed);
        std::printf("ok: an unstaged attribute reads 0, not another channel's value\n");
    }

    // --- the Encoder Bar uses the session readout, like the sheet (manual: changing a sheet's
    // readout also changes the Encoder Bar) ----------------------------------------
    {
        Programmer p;
        run(p, "Fixture 1 At 50");
        auto v = Workspace::encoder_view(p, 0, 0, 0);
        assert(v.readout == Readout::Decimal);   // non-level default stays plain
        assert(Workspace::encoder_value_text(v) == "128");
        v.readout = Readout::Percent;
        assert(Workspace::encoder_value_text(v) == "50%");
        v.readout = Readout::Hex;
        assert(Workspace::encoder_value_text(v) == "80");
        v.mixed = true;
        assert(Workspace::encoder_value_text(v) == "--");
        std::printf("ok: encoder value text follows the session readout\n");
    }

    // --- precision is carried through, because the renderer draws it ---------------
    {
        Programmer p;
        const auto v = Workspace::encoder_view(p, 0, 0, 2);
        assert(v.precision == 2);
        std::printf("ok: precision reaches the view\n");
    }

    // §F3: the Dimmer knob must move the INTENSITY, not a look-alike attribute.
    //
    // The knob is labelled "Dimmer", and main.cpp builds `At +N Dimmer` from that label, so the word
    // reaching the programmer is "dimmer". That used to be neither "dim" nor "", so it fell into the
    // ATTRIBUTE branch: success reported, an entry written under a name that resolves to no DMX
    // channel. Measured before the fix, on the wire: `At +10 Dimmer` returned ok twice and left
    // channel 1 at 0, while `At +10 dim` gave 26. A control that says it worked and changes nothing is
    // exactly what §F4 exists to catch.
    {
        Programmer p;
        run(p, "Fixture 1");
        const auto r = p.apply(parse_command("At 40 Dimmer", kNoAttrs));
        assert(r.ok);
        // Intensity lives in raw_values(); an equal-named entry in attributes() would be the bug.
        const auto it = p.raw_values().find(1);
        assert(it != p.raw_values().end());
        assert(it->second == 40.0);
        assert(p.attributes().find({1, "dimmer"}) == p.attributes().end());
        // The show's own spelling must land on the same place.
        Programmer q;
        run(q, "Fixture 1");
        assert(q.apply(parse_command("At 40 dim", kNoAttrs)).ok);
        assert(q.raw_values().at(1) == 40.0);
        std::printf("ok: the Dimmer knob writes intensity, not a look-alike attribute\n");
    }

    std::printf("all encoder tests passed\n");
    return 0;
}
