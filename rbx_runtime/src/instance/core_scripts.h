#pragma once

#include <functional>
#include <string>

struct lua_State;

namespace rbx {

class Instance;

using CoreScriptLoader =
    std::function<bool(lua_State*, const std::string&, Instance*, std::string*)>;

CoreScriptLoader& core_script_loader();

} // namespace rbx
