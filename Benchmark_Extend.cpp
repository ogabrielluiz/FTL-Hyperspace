#include "Benchmark_Extend.h"
#include "Global.h"   // hs_log_file (Global.h:92); FileHelper::getUserFolder via FTLGame.h (Global.h:7)
#include <cstdio>
#include <fstream>
#include <iterator>
#ifdef _WIN32
#include <windows.h>
#endif

namespace {
    std::string observation_directory = "";

    std::string get_observation_dir()
    {
        if (!observation_directory.empty()) {
            return observation_directory;
        }
        return FileHelper::getUserFolder();   // returns path with trailing separator
    }

    const char* kObservationFile = "ftl_agent_observation.json";
    const char* kObservationTemp = "ftl_agent_observation.json.tmp";
}

bool hs_benchmark_write_observation(const char* json_str)
{
    if (json_str == nullptr) {
        return false;
    }
    std::string dir = get_observation_dir();
    std::string final_path = dir + kObservationFile;
    std::string temp_path = dir + kObservationTemp;

    try {
        {
            std::ofstream temp_file(temp_path, std::ios::binary);
            if (!temp_file.is_open()) {
                hs_log_file("[Benchmark] Failed to open temp file: %s\n", temp_path.c_str());
                return false;
            }
            temp_file << json_str;
            if (!temp_file) {
                hs_log_file("[Benchmark] Failed to write temp file: %s\n", temp_path.c_str());
                return false;
            }
        } // ofstream closed/flushed here before rename

#ifdef _WIN32
        if (!ReplaceFileA(final_path.c_str(), temp_path.c_str(), nullptr, 0, nullptr, nullptr)) {
            if (std::rename(temp_path.c_str(), final_path.c_str()) != 0) {
                hs_log_file("[Benchmark] Rename failed: %s -> %s\n", temp_path.c_str(), final_path.c_str());
                return false;
            }
        }
#else
        if (std::rename(temp_path.c_str(), final_path.c_str()) != 0) {
            hs_log_file("[Benchmark] Rename failed: %s -> %s\n", temp_path.c_str(), final_path.c_str());
            return false;
        }
#endif
        return true;
    } catch (const std::exception& e) {
        hs_log_file("[Benchmark] Exception in write_observation: %s\n", e.what());
        return false;
    }
}

std::string hs_benchmark_read_observation()
{
    std::string dir = get_observation_dir();
    std::string path = dir + kObservationFile;
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return "";
    }
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
}

const char* hs_benchmark_read_action()
{
    static std::string buffer;          // static lifetime → valid for SWIG Lua string typemap
    buffer.clear();
    std::string path = get_observation_dir() + "ftl_agent_action.json";
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return buffer.c_str();          // "" — absent action file is normal, not an error
    }
    buffer.assign((std::istreambuf_iterator<char>(file)),
                  std::istreambuf_iterator<char>());
    return buffer.c_str();
}

void hs_benchmark_reload_dev()
{
    std::string dir = get_observation_dir();

    // Only reload when a marker file is present (cheap to check each tick).
    std::string marker = dir + "ftl_bench_reload";
    {
        std::ifstream mk(marker);
        if (!mk.is_open()) {
            return;
        }
    }
    std::remove(marker.c_str());

    std::string path = dir + "ftl_bench_dev.lua";
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        hs_log_file("[Benchmark] reload: dev script not found: %s\n", path.c_str());
        return;
    }
    std::string code((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());
    // runLuaString uses the C luaL_loadbufferx (bypasses the stripped Lua 'load').
    Global::GetInstance()->getLuaContext()->runLuaString(code);
}

void hs_benchmark_set_observation_path(const char* path)
{
    observation_directory = (path != nullptr) ? path : "";
}
