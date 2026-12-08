#pragma once
#include "interactive_scene.hpp"
#include "embed/eval.h"

class InteractiveRun;
struct ScriptReply {
    std::string text;
    bool incomplete = false;
};

class ProjectScript {
  public:
    ProjectScript(const Scene &scene, const fs::path &path);
    InteractiveSpec spec;
    std::vector<ScriptWords> sensors, completions, meshEvents;
    struct KeyEvents { ScriptWords down, up; };
    std::map<unsigned, KeyEvents> keyEvents;
    std::set<std::string> timerNames;
    std::string lastEvent, diagnostic;
    ScriptReply submit(const std::string &source, InteractiveRun *run, int frame);
    void validateSensors(const InteractiveSpec& effective) const;
    void event(const ScriptWords &event, InteractiveRun &run, int frame);

  private:
    struct Binding {
        ProjectScript *self;
        std::string name;
    };
    using Handle = std::unique_ptr<pscm_handle, decltype(&pscm_release)>;
    const Scene &scene;
    std::unique_ptr<FILE, decltype(&fclose)> output{nullptr, fclose};
    std::unique_ptr<pscm_vm, decltype(&pscm_vm_destroy)> vm{nullptr, pscm_vm_destroy};
    std::map<std::string, Binding> bindings;
    std::map<ScriptWords, Handle> handlers;
    std::map<ScriptWords, ScriptForms> actions;
    InteractiveRun *current = nullptr;
    int frame = 0, dispatchDepth = 0;
    bool initializing = true;
    static scm_val native(void *data, size_t argc, const scm_val *argv);
    size_t node(const std::string &name) const;
    std::array<float, 3> position(const std::string &name) const;
    bool dynamicBody(const std::string& name) const;
    void subscribe(const ScriptWords &key);
    std::string dispatch(const ScriptWords &key);
    std::string execute(const ScriptWords &words);
};
