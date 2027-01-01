#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/control/Fire.h>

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
}
