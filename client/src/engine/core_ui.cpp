#include "engine/core_ui.h"

#include "engine.h"
#include "instance/class_registry.h"
#include "instance/core_scripts.h"
#include "instance/instance.h"
#include "solve/standardize.h"

#include "lua.h"
#include "luacode.h"
#include "lualib.h"

#include <curl/curl.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace rbxclient {

namespace {

size_t write_cb(char* data, size_t sz, size_t n, void* user) {
    auto* out = static_cast<std::vector<uint8_t>*>(user);
    out->insert(out->end(), reinterpret_cast<uint8_t*>(data),
                reinterpret_cast<uint8_t*>(data) + sz * n);
    return sz * n;
}

bool fetch(const std::string& path, std::vector<uint8_t>* out,
           std::string* err) {
    CURL* curl = curl_easy_init();
    if (!curl) {
        *err = "curl init failed";
        return false;
    }
    const std::string url = "http://corescripts.local/" + path;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 3L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 120L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, out);
    const CURLcode rc = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    if (rc != CURLE_OK) {
        *err = std::string("fetch ") + path + ": " + curl_easy_strerror(rc);
        return false;
    }
    if (status != 200) {
        *err = "fetch " + path + ": http " + std::to_string(status);
        return false;
    }
    return true;
}

struct State {
    std::vector<rbx::Ref<rbx::Instance>> instances;
    std::unordered_map<const rbx::Instance*, uint32_t> module_index;
    std::unordered_map<std::string, uint32_t> named;
    rbxch::engine::Environment* env = nullptr;
};

State& state() {
    static State s;
    return s;
}

bool load_module(uint32_t k, std::vector<uint8_t>* code, std::string* err) {
    std::vector<uint8_t> raw;
    if (!fetch("m/" + std::to_string(k), &raw, err))
        return false;
    if (!standardize(raw, nullptr, err))
        return false;
    *code = std::move(raw);
    return true;
}

const char* kDriver = R"LUA(
if not Path2DControlPoint then
	Path2DControlPoint = {}
	Path2DControlPoint.new = function(pos, lt, rt)
		return {Position = pos, LeftTangent = lt, RightTangent = rt}
	end
end
local dmi = __PatchRoot:FindFirstChild("DataModelInstances")
if dmi then
	for _, svc in ipairs(dmi:GetChildren()) do
		local ok, target = pcall(function() return game:GetService(svc.Name) end)
		if ok and target then
			for _, c in ipairs(svc:GetChildren()) do c.Parent = target end
		end
	end
end
local cg = game:GetService("CoreGui")
local ok, err = pcall(function()
	game:GetService("ScriptContext"):AddCoreScriptLocal("StarterScript", cg.RobloxGui)
end)
if not ok then warn("[corescripts] StarterScript: " .. tostring(err)) else print("[corescripts] StarterScript started") end
)LUA";

}

bool start_core_scripts(rbxch::engine::Environment& env, rbx::Instance*,
                        std::string* err) {
    std::vector<uint8_t> bundle;
    if (!fetch("index", &bundle, err))
        return false;
    if (bundle.size() < 12 || std::memcmp(bundle.data(), "RBXCS1", 6) != 0) {
        *err = "bad core script index";
        return false;
    }
    State& st = state();
    st.env = &env;
    size_t o = 8;
    uint32_t n;
    std::memcpy(&n, &bundle[o], 4);
    o += 4;
    st.instances.assign(n, rbx::Ref<rbx::Instance>());
    std::vector<uint32_t> parent(n);
    static const char* cls[] = {"Folder", "ModuleScript", "StringValue",
                                "LocalizationTable"};
    for (uint32_t i = 0; i < n; ++i) {
        if (o + 7 > bundle.size()) {
            *err = "truncated core script index";
            return false;
        }
        uint32_t pid;
        uint16_t nl;
        std::memcpy(&pid, &bundle[o], 4);
        const uint8_t cc = bundle[o + 4];
        std::memcpy(&nl, &bundle[o + 5], 2);
        o += 7;
        std::string name(reinterpret_cast<const char*>(&bundle[o]), nl);
        o += nl;
        if (cc > 3) {
            *err = "bad class code";
            return false;
        }
        st.instances[i] = rbx::instantiate(rbx::find_class(cls[cc]));
        st.instances[i]->set_name(name);
        parent[i] = pid;
        uint32_t len = 0;
        if (cc >= 1) {
            std::memcpy(&len, &bundle[o], 4);
            o += 4;
        }
        if (cc == 1) {
            st.module_index[st.instances[i].get()] = i;
            st.named.emplace(name, i);
        } else if (cc == 2) {
            st.instances[i]->set_internal_prop(
                "Value",
                rbx::Variant(std::string(
                    reinterpret_cast<const char*>(&bundle[o]), len)));
        }
        o += len;
    }
    rbx::Instance* root = nullptr;
    for (uint32_t i = 0; i < n; ++i) {
        if (parent[i] == 0xFFFFFFFFu) {
            if (!root)
                root = st.instances[i].get();
            continue;
        }
        std::string e;
        st.instances[i]->reparent(st.instances[parent[i]].get(), &e);
    }
    if (!root) {
        *err = "core script tree has no root";
        return false;
    }

    rbxch::engine::set_module_loader(
        env, [](const rbx::Instance* m, std::vector<uint8_t>* out) {
            State& s = state();
            const auto it = s.module_index.find(m);
            if (it == s.module_index.end())
                return false;
            std::string e;
            if (!load_module(it->second, out, &e)) {
                std::fprintf(stderr, "[corescripts] %s\n", e.c_str());
                return false;
            }
            return true;
        });

    rbx::core_script_loader() = [](lua_State*, const std::string& name,
                                   rbx::Instance* par, std::string* e) {
        State& s = state();
        const auto it = s.named.find(name);
        if (it == s.named.end()) {
            *e = "unknown core script";
            return false;
        }
        std::vector<uint8_t> code;
        if (!load_module(it->second, &code, e))
            return false;
        rbx::Ref<rbx::Instance> sc =
            rbx::instantiate(rbx::find_class("LocalScript"));
        sc->set_name(name);
        std::string re;
        if (par)
            sc->reparent(par, &re);
        const rbxch::Result r = rbxch::engine::execute(
            *s.env, code.data(), code.size(), sc.get());
        if (r.status != rbxch::Status::Ok) {
            *e = r.error;
            return false;
        }
        return true;
    };

    lua_State* L = rbxch::engine::state(env);
    rbx::Instance::push(L, root);
    lua_setglobal(L, "__PatchRoot");

    size_t outsz = 0;
    char* bc = luau_compile(kDriver, std::strlen(kDriver), nullptr, &outsz);
    const rbxch::Result r = rbxch::engine::execute(env, bc, outsz, nullptr);
    std::free(bc);
    if (r.status != rbxch::Status::Ok) {
        *err = r.error;
        return false;
    }
    return true;
}

}
