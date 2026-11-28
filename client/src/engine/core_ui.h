#pragma once

#include <string>

namespace rbxch::engine {
struct Environment;
}
namespace rbx {
class Instance;
}

namespace rbxclient {

bool start_core_scripts(rbxch::engine::Environment& env, rbx::Instance* dm,
                        std::string* err);

}
