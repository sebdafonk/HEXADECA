#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/session/BankEditing.h>

using namespace decatrack;

TEST_CASE ("A copied step is pasted whole on another track and cleared")
{
    model::Project project;
    const session::PatternRef ref {};
    auto& source = project.editPattern (0, 0).step (0, 3);
    source.trig = model::TrigType::Sample;
    source.setLock (model::ParamId::Pitch, 7.0f);
    source.setMicroTiming (-3);

    session::Clipboard clipboard;
    CHECK_FALSE (session::pasteStep (project, ref, 1, 5, clipboard)); // rien de copié

    session::copyStep (project, ref, 0, 3, clipboard);
    CHECK (session::pasteStep (project, ref, 1, 5, clipboard));
    CHECK (project.pattern (0, 0).step (1, 5) == project.pattern (0, 0).step (0, 3));
    CHECK_FALSE (session::pasteStep (project, ref, 1, 5, clipboard)); // déjà identique
    CHECK_FALSE (session::pasteStep (project, ref, 99, 5, clipboard));

    CHECK (session::clearStep (project, ref, 0, 3));
    CHECK (project.pattern (0, 0).step (0, 3) == model::Step {});
    CHECK_FALSE (session::clearStep (project, ref, 0, 3));
}
