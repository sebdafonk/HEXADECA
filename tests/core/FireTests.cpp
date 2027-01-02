#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/control/Fire.h>
#include <decatrack/core/control/SlMkIII.h>

namespace fire = decatrack::fire;

TEST_CASE ("Akai Fire pads, port names and colour message", "[core][control][fire]")
{
    CHECK (fire::padOfNote (53) == -1);
    CHECK (fire::padOfNote (54) == 0);
    CHECK (fire::padOfNote (117) == 63);
    CHECK (fire::isFirePort ("FL STUDIO FIRE"));
    CHECK (fire::isFirePort ("Akai Fire MIDI 1"));
    CHECK_FALSE (fire::isFirePort ("Firewire 410"));

    fire::Frame a {}, b {};
    a[0] = { 127, 0, 0 };
    CHECK (fire::padMessage (a, b, false) == std::vector<std::uint8_t> { 0x47, 0x7F, 0x43, 0x65, 0, 4, 0, 127, 0, 0 });
    CHECK (fire::padMessage (a, a, false).empty());
    CHECK (fire::padMessage (a, a, true).size() == 262);
    CHECK (fire::led (0xff0000, 1.0f) == fire::Rgb { 127, 0, 0 });
    CHECK (fire::led (0xff0000, 0.0f) == fire::Rgb {});
}

TEST_CASE ("Akai Fire screen bitmap", "[core][control][fire]")
{
    fire::Screen screen;
    screen.plot (0, 0);
    CHECK (screen.data[5] == 0x40);
    CHECK (screen.at (0, 0));
    CHECK_FALSE (screen.at (1, 0));

    fire::Screen full;
    full.fill (0, 0, 128, 64);

    for (std::size_t i = 4; i < full.data.size(); ++i)
        CHECK (full.data[i] < 128);

    CHECK (fire::screenMessage (full).size() == 1181);
    const auto idle = fire::lampMessages ({}), busy = fire::lampMessages ({ true, true, true, true, { 1, 2, 3, 0 } });
    CHECK ((idle[0][1] == 51 && idle[1][1] == 52 && idle[2][1] == 53 && idle[0][2] == 1 && idle[1][2] == 2 && idle[2][2] == 1));
    CHECK ((busy[0][2] == 3 && busy[1][2] == 1 && busy[2][2] == 3));
    CHECK ((idle[3][1] == 50 && idle[3][2] == 0 && busy[3][2] == 3 && idle[4][1] == 48 && busy[4][2] == 3));
    CHECK ((busy[5][1] == 36 && busy[6][1] == 40 && busy[6][2] == 2 && busy[8][2] == 3 && busy[10][2] == 4 && busy[12][2] == 0));
    for (const auto& x : fire::lampMessages ({ true, true, true, true, { 1, 2, 3, 0 } }, true)) CHECK (x[2] == 0);
}

TEST_CASE ("Novation SL MkIII ports, LEDs and screens", "[core][control][slmk3]")
{
    namespace sl = decatrack::sl;

    for (int i = 0; i < sl::kPads; ++i)
        CHECK (sl::padOfNote (sl::padNote (i)) == i);

    CHECK (sl::padOfNote (104) == -1);
    CHECK (sl::isControlPort ("MIDIIN2 (Novation SL MkIII)"));
    CHECK (sl::isControlPort ("Novation SL MkIII SL MkIII InControl"));
    CHECK_FALSE (sl::isControlPort ("Novation SL MkIII"));
    CHECK (sl::isKeysPort ("Novation SL MkIII"));
    CHECK_FALSE (sl::isKeysPort ("MIDIIN3 (Novation SL MkIII)"));

    sl::Frame a {}, b {};
    a.rgb[sl::ledPad1] = { 127, 0, 5 };
    const auto one = sl::ledMessages (a, b, false);
    REQUIRE (one.sysex.size() == 1);
    CHECK (one.sysex[0] == sl::Bytes { 0x00, 0x20, 0x29, 0x02, 0x0A, 0x01, 0x03, 38, 0x01, 127, 0, 5 });
    CHECK_FALSE (sl::hasRgbLed (36)); // PLAY et LOOP restent à la palette

    sl::Screens s {}, t {};
    t[2].text[0] = "CUTOFF";
    const auto change = sl::screenMessages (t, s, false);
    REQUIRE (change.size() == 1);
    CHECK (change[0] == sl::Bytes { 0x00, 0x20, 0x29, 0x02, 0x0A, 0x01, 0x02, 2, 1, 0, 'C', 'U', 'T', 'O', 'F', 'F', 0 });

    CHECK (sl::paletteFor (0xff0000, false) == 5);
    CHECK (sl::paletteFor (0xff0000, true) == 7);
    CHECK (sl::paletteFor (0x9b6cff, false) == 49); // l'accent violet
    CHECK (sl::paletteFor (0xffab45, false) == 9);
}
