#include "aige/scripting/LuaRuntime.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {
int failures = 0;

void check(bool condition, const char* description) {
    if (condition) {
        std::cout << "[PASS] " << description << '\n';
    } else {
        std::cerr << "[FAIL] " << description << '\n';
        ++failures;
    }
}
}

int main() {
    aige::LuaRuntime runtime;
    check(!runtime.isInitialized(), "runtime starts uninitialized");
    check(!runtime.executeString("return 1"), "reject execution before initialization");
    check(runtime.initialize(), "initialize Lua runtime");
    check(runtime.isInitialized(), "runtime reports initialized state");
    check(runtime.initialize(), "initialization is idempotent");
    check(runtime.executeString("assert(type(input) == 'table' and type(input.is_key_down) == 'function')"),
          "register gameplay input API");
    runtime.setKeyDown("W", true);
    check(runtime.executeString("assert(input.is_key_down('w') and input.is_key_down('W'))"),
          "Lua detects a pressed key case-insensitively");
    runtime.setKeyDown("W", false);
    check(runtime.executeString("assert(not input.is_key_down('w'))"),
          "Lua detects a released key");
    runtime.setKeyDown("Left Shift", true);
    check(runtime.executeString("assert(input.is_key_down('leftshift'))"),
          "normalize named keys from SDL");
    runtime.clearInputKeys();
    check(runtime.executeString("assert(not input.is_key_down('leftshift'))"),
          "clear pressed keys when input focus is lost");

    check(runtime.executeString("AIGE_TEST_VALUE = 42"), "execute valid in-memory script");
    check(runtime.executeString("assert(AIGE_TEST_VALUE == 42)"),
          "preserve Lua globals between script executions");
    check(runtime.executeString("AIGE_STARTS = 0; AIGE_DT = 0; function OnStart() AIGE_STARTS = AIGE_STARTS + 1 end; function OnUpdate(dt) AIGE_DT = dt end"),
          "define lifecycle callbacks");
    check(runtime.callFunction("OnStart"), "invoke OnStart callback");
    check(runtime.callFunction("OnUpdate", 0.125f), "invoke OnUpdate with delta time");
    check(runtime.executeString("assert(AIGE_STARTS == 1 and math.abs(AIGE_DT - 0.125) < 0.0001)"),
          "lifecycle callbacks update Lua state and receive delta time");
    check(runtime.callFunction("MissingOptionalCallback"), "allow optional lifecycle callbacks");
    check(runtime.executeString("function BrokenCallback() error('callback failure') end"),
          "prepare callback failure test");
    check(!runtime.callFunction("BrokenCallback"), "report Lua lifecycle callback errors");
    check(!runtime.executeString("this is not valid Lua", "syntax_error"),
          "report Lua syntax errors");
    check(!runtime.lastError().empty(), "retain useful error after syntax failure");
    check(!runtime.executeString("error('intentional test error')", "runtime_error"),
          "report Lua runtime errors");
    check(runtime.executeString("assert(AIGE_TEST_VALUE == 42)"),
          "runtime remains usable after script errors");
    check(!runtime.executeString(""), "reject empty in-memory scripts");
    check(runtime.executeString("assert(dofile == nil and loadfile == nil and load == nil)"),
          "keep unsafe base-library loaders unavailable");

    const auto scriptPath = std::filesystem::temp_directory_path() / "aige_lua_runtime_test.lua";
    {
        std::ofstream script(scriptPath);
        script << "AIGE_FILE_VALUE = 'loaded from file'\n";
    }
    check(runtime.executeFile(scriptPath.string()), "execute Lua script from file");
    check(runtime.executeString("assert(AIGE_FILE_VALUE == 'loaded from file')"),
          "preserve globals after file execution");
    check(!runtime.executeFile(""), "reject empty script file path");
    check(!runtime.executeFile((scriptPath.string() + ".missing")),
          "report missing Lua script file");
    check(runtime.executeString("assert(AIGE_FILE_VALUE == 'loaded from file')"),
          "runtime remains usable after file load failure");

    std::error_code ec;
    std::filesystem::remove(scriptPath, ec);
    check(!ec, "remove temporary Lua script");

    if (failures != 0) {
        std::cerr << failures << " Lua runtime test(s) failed.\n";
        return 1;
    }
    std::cout << "All Lua runtime tests passed.\n";
    return 0;
}
