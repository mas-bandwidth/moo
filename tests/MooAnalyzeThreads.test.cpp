// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
//
// moo-analyze checks modules on several threads (CLI/src/Analyze.cpp). The Frontend has one InternalErrorReporter,
// and a check that writes its module name into it races every other check: two such writes free one string twice.
#include "Fixture.h"

#include "doctest.h"

#include <atomic>
#include <thread>

LUAU_FASTFLAG(DebugLuauForceOldSolver)
LUAU_FASTFLAG(LuauCyclicRequireTypeInference)

using namespace Luau;

TEST_SUITE_BEGIN("MooAnalyzeThreads");

TEST_CASE_FIXTURE(Fixture, "a_check_does_not_write_to_the_shared_error_reporter")
{
    fileResolver.source["game/a_module_name_too_long_for_the_small_string"] = "--!strict\nreturn 1";

    getFrontend().check("game/a_module_name_too_long_for_the_small_string");

    CHECK(getFrontend().iceHandler.moduleName == "");
}

TEST_CASE_FIXTURE(Fixture, "an_old_solver_check_does_not_write_to_the_shared_error_reporter")
{
    ScopedFastFlag oldSolver{FFlag::DebugLuauForceOldSolver, true};
    fileResolver.source["game/a_module_name_too_long_for_the_small_string"] = "--!strict\nreturn 1";

    getFrontend().setLuauSolverMode(SolverMode::Old);
    getFrontend().check("game/a_module_name_too_long_for_the_small_string");

    CHECK(getFrontend().iceHandler.moduleName == "");
}

TEST_CASE_FIXTURE(Fixture, "a_cycle_check_does_not_write_to_the_shared_error_reporter")
{
    ScopedFastFlag newSolver{FFlag::DebugLuauForceOldSolver, false};
    ScopedFastFlag cycles{FFlag::LuauCyclicRequireTypeInference, true};
    fileResolver.source["game/A"] = "--!strict\nlocal B = require(game.B)\nreturn {}";
    fileResolver.source["game/B"] = "--!strict\nlocal A = require(game.A)\nreturn {}";

    getFrontend().setLuauSolverMode(SolverMode::New);
    getFrontend().check("game/A");

    CHECK(getFrontend().iceHandler.moduleName == "");
}

TEST_CASE_FIXTURE(Fixture, "modules_check_on_eight_threads")
{
    constexpr int kModules = 64;
    constexpr int kThreads = 8;
    constexpr int kRounds = 8;

    std::vector<std::string> names;
    for (int i = 0; i < kModules; ++i)
    {
        names.push_back("game/a_module_name_too_long_for_the_small_string_" + std::string(size_t(i), 'x'));
        fileResolver.source[names.back()] = "--!strict\nlocal t = {a = 1}\nt.b = t.a\nreturn t";
    }

    Frontend& frontend = getFrontend();

    for (int round = 0; round < kRounds; ++round)
    {
        for (const std::string& name : names)
        {
            frontend.markDirty(name);
            frontend.queueModuleCheck(name);
        }

        std::vector<std::thread> threads;
        std::vector<std::function<void()>> queued;
        std::atomic<size_t> next = 0;

        std::vector<ModuleName> checked = frontend.checkQueuedModules(
            std::nullopt,
            [&](std::vector<std::function<void()>> tasks)
            {
                // the modules require nothing, so every task comes in this one call
                REQUIRE(threads.empty());
                queued = std::move(tasks);
                for (int i = 0; i < kThreads; ++i)
                    threads.emplace_back(
                        [&]
                        {
                            for (size_t task = next++; task < queued.size(); task = next++)
                                queued[task]();
                        }
                    );
            }
        );

        for (std::thread& thread : threads)
            thread.join();

        CHECK(checked.size() == size_t(kModules));
    }
}

TEST_SUITE_END();
