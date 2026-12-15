from app.diagnostics import parse_diagnostics


def test_parse_msvc_error_and_warning():
    items = parse_diagnostics(
        "src\\Player.cpp(42,7): error C2065: 'speed' : undeclared identifier\n"
        "src\\World.cpp(9): warning C4101: unused variable"
    )
    assert len(items) == 2
    assert items[0]["tool"] == "msvc"
    assert items[0]["code"] == "C2065"
    assert (items[0]["line"], items[0]["column"]) == (42, 7)
    assert items[1]["severity"] == "warning"


def test_parse_gcc_and_clang_diagnostics():
    items = parse_diagnostics(
        "src/player.cpp:18:4: error: expected ';' before '}' token\n"
        "src/world.cpp:7: warning: unused variable 'x'"
    )
    assert len(items) == 2
    assert items[0]["tool"] == "gcc"
    assert items[0]["line"] == 18
    assert items[1]["severity"] == "warning"


def test_parse_cmake_and_ctest_failures():
    items = parse_diagnostics(
        "CMake Error at CMakeLists.txt:23 (add_subdirectory):\n"
        "The following tests FAILED:\n"
        "  2 - PhysicsCollision (Failed)\n"
    )
    assert items[0]["tool"] == "cmake"
    assert items[0]["line"] == 23
    assert items[1]["tool"] == "ctest"
    assert "PhysicsCollision" in items[1]["message"]


def test_diagnostics_are_deduplicated_and_bounded():
    line = "src/a.cpp:1:2: error: broken"
    items = parse_diagnostics("\n".join([line] * 80))
    assert len(items) == 1
    long_message = "src/a.cpp:1:2: error: " + ("x" * 2000)
    assert len(parse_diagnostics(long_message)[0]["message"]) == 1000


def test_unrecognized_output_is_not_misclassified():
    assert parse_diagnostics("normal build output\nlinking target AIGE") == []
