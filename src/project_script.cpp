#include "project_input.hpp"
#include "project_script.hpp"
#include "interactive_runtime.hpp"
#ifdef _WIN32
#include "app_control.hpp"
#endif
#include <iomanip>
#include <sstream>

namespace {
std::string word(scm_val v) {
    if (scm_is_symbol(v))
        return static_cast<scm_symbol_t *>(scm_to_ptr(v))->name;
    if (scm_is_string(v)) {
        auto s = static_cast<scm_string_t *>(scm_to_ptr(v));
        return {s->data, s->length};
    }
    if (scm_is_fixnum(v))
        return std::to_string(scm_to_fixnum(v));
    if (scm_is_flonum(v)) {
        std::ostringstream s;
        s.imbue(std::locale::classic());
        s << std::setprecision(17) << static_cast<scm_flonum_t *>(scm_to_ptr(v))->value;
        return s.str();
    }
    throw std::runtime_error("Expected a name or number");
}
float real(const std::string &input) {
    float value;
    std::istringstream number(input);
    number.imbue(std::locale::classic());
    if (input.empty() || input.front() == '+' || !(number >> std::noskipws >> value) || !number.eof() || !std::isfinite(value))
        throw std::runtime_error("Expected a finite number");
    return value;
}
} // namespace
ProjectScript::ProjectScript(const Scene &scene, const fs::path &path) : scene(scene) {
    spec.physicsEngine = PhysicsEngine::bullet3;
    auto file = projectFile(path, "inter", scene.language);
    auto source = projectExists(file) ? readTextFile(file) : std::string{};
    if (scene.language == ProjectLanguage::scheme) {
#ifdef _WIN32
        // The Windows CRT tmpfile uses the drive root, which a desktop user may not own.
        auto scratch = fs::temp_directory_path() / ("toyfix-" + newWindowId() + ".tmp");
        FILE *stream = nullptr;
        _wfopen_s(&stream, scratch.c_str(), L"w+bxD");
        output.reset(stream);
#else
        output.reset(std::tmpfile());
#endif
        if (!output)
            throw std::runtime_error("Cannot open Scheme output stream");
        pscm_error error{};
        vm.reset(pscm_vm_create(output.get(), &error));
        if (!vm)
            throw std::runtime_error(error.message);
        pscm_vm_set_budget(vm.get(), 100000);
        for (auto name : {"body", "on!", "channel", "cycle-channel", "current-look", "play-clip", "velocity", "reset", "inspect", "emit", "after", "cancel-timer"}) {
            auto &binding = bindings[name];
            binding = {this, name};
            if (!pscm_register(vm.get(), name, 0, binding.name == "channel" ? SIZE_MAX : 8, native, &binding, &error))
                throw std::runtime_error(error.message);
        }
        if (!source.empty() &&
            pscm_eval(vm.get(), file.u8string().c_str(), source.c_str(), nullptr, &error) != PSCM_OK)
            throw std::runtime_error(file.u8string() + ": " + error.message);
    } else if (!source.empty()) {
        auto program = readYamlProgram(source);
        for (const auto &declaration : program.setup)
            execute(declaration);
        for (auto &rule : program.rules) {
            subscribe(rule.event);
            actions.emplace(std::move(rule.event), std::move(rule.actions));
        }
    }
    initializing = false;
}

size_t ProjectScript::node(const std::string &name) const {
    for (size_t i = 0; i < scene.objects.size(); ++i)
        if (scene.objects[i].matchesSidecarName(name))
            return i;
    throw std::runtime_error("Unknown node: " + name);
}

bool ProjectScript::dynamicBody(const std::string &name) const {
    const auto &object = scene.objects[node(name)];
    if (object.physics)
        return object.physics->body == "dynamic";
    auto collider = spec.colliderFor(object);
    return collider && collider->body == "dynamic";
}

void ProjectScript::validateSensors(const InteractiveSpec &effective) const {
    for (const auto &event : sensors) {
        auto actor = effective.colliderFor(scene.objects[node(event[1])]);
        auto sensor = effective.colliderFor(scene.objects[node(event[2])]);
        if (!actor || actor->body != "dynamic" || !sensor || !sensor->isSensor())
            throw std::runtime_error("The entered handler requires dynamic " + event[1] + " and sensor " +
                                     event[2]);
    }
}

void ProjectScript::subscribe(const ScriptWords &key) {
    if (!initializing)
        throw std::runtime_error("Register handlers in the project script");
    if (handlers.count(key) || actions.count(key))
        throw std::runtime_error("Duplicate event handler");
    if (key == ScriptWords{"start"})
        return;
    if (key.size() == 2 && key[0] == "signal" && !key[1].empty()) return;
    if (key.size() == 2 && (key[0] == "key-down" || key[0] == "key-up")) {
        auto& events = keyEvents[interactiveInputKey(key[1])];
        auto& binding = key[0] == "key-down" ? events.down : events.up;
        if (!binding.empty()) throw std::runtime_error("Duplicate keyboard handler: " + key[1]);
        binding = key;
        return;
    }
    if (key.size() == 2 && (key[0] == "pressed" || key[0] == "released")) {
        if (scene.objects[node(key[1])].batches.empty())
            throw std::runtime_error("Mouse handler requires a mesh: " + key[1]);
        meshEvents.push_back(key);
        return;
    }
    if (key.size() == 2 && key[0] == "timer" && !key[1].empty()) {
        timerNames.insert(key[1]);
        return;
    }
    if (key.size() == 3 && key[0] == "finished") {
        node(key[1]);
        if (!scene.clips.count(key[2])) throw std::runtime_error("Unknown animation clip: " + key[2]);
        completions.push_back(key);
        return;
    }
    if (key.size() != 3 || key.front() != "entered")
        throw std::runtime_error("Expected start, signal name, key-down key, key-up key, pressed mesh, released mesh, entered actor sensor, finished node clip, or timer name");
    auto effective = spec;
    effective.applySceneEdits(scene);
    const auto* sensor = effective.colliderFor(scene.objects[node(key[2])]);
    if (!dynamicBody(key[1]) || !sensor || !sensor->isSensor())
        throw std::runtime_error("Declare a dynamic body and a sensor before the entered handler");
    sensors.push_back(key);
}

scm_val ProjectScript::native(void *data, size_t argc, const scm_val *argv) {
    auto &binding = *static_cast<Binding *>(data);
    auto &self = *binding.self;
    char message[512]{};
    try {
        if (binding.name == "on!") {
            if (argc != 2 || !scm_is_closure(argv[1]))
                throw std::runtime_error("Expected (on! '(event ...) procedure)");
            ScriptWords key;
            auto list = argv[0];
            while (scm_is_pair(list) && key.size() < 4) {
                key.push_back(word(scm_car(list)));
                list = scm_cdr(list);
            }
            if (!scm_is_nil(list))
                throw std::runtime_error("Invalid event signature");
            self.subscribe(key);
            Handle proc(pscm_retain(self.vm.get(), argv[1]), pscm_release);
            if (!proc)
                throw std::runtime_error("Cannot retain handler");
            self.handlers.emplace(std::move(key), std::move(proc));
            return SCM_VOID;
        }
        if (binding.name == "inspect" && argc == 1) {
            auto xyz = self.position(word(argv[0]));
            scm_val value;
            pscm_error error{};
            if (!pscm_with_vm(
                    self.vm.get(),
                    [](void *data, size_t, const scm_val *) {
                        auto p = static_cast<float *>(data);
                        scm_val result = SCM_NIL;
                        for (int i = 2; i >= 0; --i)
                            result = scm_cons(scm_make_flonum(p[i]), result);
                        return result;
                    },
                    xyz.data(), 0, nullptr, &value, &error))
                throw std::runtime_error(error.message);
            return value;
        }
        ScriptWords args{binding.name};
        for (size_t i = 0; i < argc; ++i)
            args.push_back(word(argv[i]));
        auto result = self.execute(args);
        if (result.empty())
            return SCM_VOID;
        struct String {
            const char *text;
            size_t length;
        } str{result.data(), result.size()};
        scm_val value;
        pscm_error error{};
        if (!pscm_with_vm(
                self.vm.get(),
                [](void *p, size_t, const scm_val *) {
                    auto &s = *static_cast<String *>(p);
                    return scm_make_string(s.text, s.length);
                },
                &str, 0, nullptr, &value, &error))
            throw std::runtime_error(error.message);
        return value;
    } catch (const std::exception &e) {
        std::snprintf(message, sizeof(message), "%s", e.what());
    }
    pscm_fail(message);
    return SCM_VOID;
}

std::array<float, 3> ProjectScript::position(const std::string &name) const {
    const auto index = node(name);
    auto pose = scene.worldPoses(frame, current ? &current->localOffsets : nullptr).at(index);
    return {pose[12], pose[13], pose[14]};
}

std::string ProjectScript::execute(const ScriptWords &w) {
    if (w.empty())
        throw std::runtime_error("Expected a command");
    if (w[0] == "channel") {
        if (!initializing || w.size() < 3)
            throw std::runtime_error("Declare a channel with a mesh and ordered material names in project setup");
        if (scene.objects[node(w[1])].batches.empty())
            throw std::runtime_error("Channel target must be a mesh: " + w[1]);
        InteractiveSpec::Channel channel;
        channel.target = w[1];
        channel.initial = w[2];
        std::set<std::string> seen;
        for (size_t i = 2; i < w.size(); ++i) {
            if (!scene.materials.count(w[i])) throw std::runtime_error("Unknown material: " + w[i]);
            if (!seen.insert(w[i]).second) throw std::runtime_error("Duplicate channel material: " + w[i]);
            channel.looks.emplace_back(w[i], fs::path{});
        }
        if (!spec.channels.emplace(w[1], std::move(channel)).second)
            throw std::runtime_error("Duplicate channel: " + w[1]);
        return {};
    }
    if (w[0] == "body" && (w.size() == 6 || w.size() == 7) && initializing) {
        node(w[1]);
        PhysicsCollider c;
        c.sensorOverride = w[2] == "sensor";
        c.body = c.isSensor() ? "static" : w[2];
        if (c.body != "static" && c.body != "dynamic")
            throw std::runtime_error("Expected static, dynamic or sensor");
        for (int i = 0; i < 3; ++i) {
            c.size[i] = real(w[3 + i]);
            if (c.size[i] <= 0)
                throw std::runtime_error("Box dimensions must be positive");
        }
        if (w.size() == 7) {
            c.friction = real(w[6]);
            if (c.friction < 0)
                throw std::runtime_error("Negative friction");
        }
        if (!spec.physics.emplace(w[1], c).second)
            throw std::runtime_error("Duplicate body " + w[1]);
        return {};
    }
    if (w[0] == "inspect" && w.size() == 2) {
        auto p = position(w[1]);
        std::ostringstream s;
        s.imbue(std::locale::classic());
        s << "[" << p[0] << ", " << p[1] << ", " << p[2] << "]";
        return s.str();
    }
    if (!current)
        throw std::runtime_error("This operation needs an Interactive run");
    if (w[0] == "current-look" && w.size() == 2) return current->currentLook(w[1]);
    if (w[0] == "cycle-channel" && w.size() == 3) {
        const float direction = real(w[2]);
        if (direction != 1 && direction != -1) throw std::runtime_error("Channel step must be 1 or -1");
        current->cycleChannel(w[1], static_cast<int>(direction));
        return {};
    }
    if (w[0] == "emit" && w.size() > 1)
        return dispatch({w.begin() + 1, w.end()});
    if ((w[0] == "after" && w.size() == 3) || (w[0] == "cancel-timer" && w.size() == 2)) {
        if (!timerNames.count(w[1])) throw std::runtime_error("No timer handler named " + w[1]);
        if (w[0] == "after") {
            const float ms = real(w[2]);
            if (ms < 1 || ms > 60000) throw std::runtime_error("Timer delay must be 1 to 60000 ms");
            current->scriptTimers.after(w[1], ms);
        } else current->scriptTimers.cancel(w[1]);
        return {};
    }
    if (w[0] == "play-clip" && w.size() == 3)
        current->playScriptClip(scene, node(w[1]), w[2]);
    else if ((w[0] == "reset" && w.size() == 2) || (w[0] == "velocity" && w.size() == 5)) {
        if (!dynamicBody(w[1]))
            throw std::runtime_error("Expected a dynamic body");
        if (w[0] == "reset")
            current->resetScriptBody(node(w[1]));
        else
            current->setScriptVelocity(node(w[1]), {real(w[2]), real(w[3]), real(w[4])});
    } else
        throw std::runtime_error("Unknown command or invalid arguments: " + w[0]);
    return {};
}

std::string ProjectScript::dispatch(const ScriptWords &key) {
    if (dispatchDepth >= 16)
        throw std::runtime_error("Event nesting limit reached");
    ++dispatchDepth;
    struct Guard {
        int &n;
        ~Guard() { --n; }
    } guard{dispatchDepth};
    auto h = handlers.find(key);
    auto a = actions.find(key);
    if (h == handlers.end() && a == actions.end())
        return "unhandled";
    if (h != handlers.end()) {
        pscm_error error{};
        if (!pscm_call(vm.get(), pscm_value(h->second.get()), 0, nullptr, nullptr, &error))
            throw std::runtime_error(error.message);
    } else
        for (const auto &op : a->second)
            execute(op);
    lastEvent.clear();
    for (const auto &w : key) {
        if (!lastEvent.empty())
            lastEvent += ' ';
        lastEvent += w;
    }
    return "handled " + lastEvent;
}

void ProjectScript::event(const ScriptWords &key, InteractiveRun &run, int at) {
    if (vm)
        pscm_vm_collect(vm.get());
    if (key == ScriptWords{"start"}) {
        diagnostic.clear();
        lastEvent.clear();
    }
    current = &run;
    frame = at;
    try {
        dispatch(key);
    } catch (const std::exception &e) {
        diagnostic = e.what();
    }
    current = nullptr;
}
ScriptReply ProjectScript::submit(const std::string &source, InteractiveRun *run, int at) {
    current = run;
    frame = at;
    struct Guard {
        InteractiveRun *&run;
        ~Guard() { run = nullptr; }
    } guard{current};
    if (source.size() > 65536 || source.find('\0') != std::string::npos)
        throw std::runtime_error("Invalid console input");
    if (!vm) {
        auto s = execute(readYamlAction(source));
        return {s.empty() ? "ok" : s};
    }
    std::rewind(output.get());
    pscm_vm_collect(vm.get());
    scm_val value = SCM_VOID;
    pscm_error error{};
    auto status = pscm_eval(vm.get(), "<repl>", source.c_str(), &value, &error);
    if (status == PSCM_INCOMPLETE)
        return {"", true};
    if (status != PSCM_OK)
        throw std::runtime_error(error.message);
    if (value != SCM_VOID)
        pscm_write_value(output.get(), value);
    auto end = std::ftell(output.get());
    std::rewind(output.get());
    std::string text(static_cast<size_t>(std::clamp(end, 0L, 8192L)), '\0');
    text.resize(std::fread(text.data(), 1, text.size(), output.get()));
    return {text.empty() ? "ok" : text};
}
