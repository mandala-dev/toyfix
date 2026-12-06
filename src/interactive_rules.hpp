#pragma once

#include "interactive_scene.hpp"

#include <functional>
#include <string_view>

unsigned interactiveInputKey(const std::string& name);

class InteractiveRules {
public:
    using BindClip = std::function<std::function<void()>(const std::string&, const std::string&)>;
    std::string inspect() const;
    using FindNode = std::function<size_t(const std::string&, bool)>;
    InteractiveRules(const InteractiveSpec& spec, InteractivePhysics& physics, const Scene& scene,
                     int frame, const FindNode& findNode, const BindClip& bindClip);
    InteractiveRules(const InteractiveRules&) = delete;
    InteractiveRules& operator=(const InteractiveRules&) = delete;
    bool key(unsigned keycode, bool down, bool repeat = false);
    void clearInput();
    bool step(float seconds);
    const std::string& hud() const { return display; }

private:
    std::string lastRule;
    struct Rule {
        std::string name;
        std::function<bool()> matches;
        std::function<bool()> condition;
        std::vector<std::function<void()>> actions;
    };
    struct Input { bool held = false, pressed = false; };

    std::map<unsigned, Input> inputs;
    std::map<std::string, int> values;
    std::vector<Rule> rules;
    InteractiveTimers timers;
    std::set<std::string> expired;
    std::vector<std::pair<std::string, const int*>> hudParts;
    std::string display;
    bool starting = true;
    float seconds = 0;

    using BodyLookup = std::function<size_t(const std::string&, std::string_view)>;
    int& variable(const std::string& name);
    void compileEvent(Rule& rule, const std::string& source, const std::map<std::string, unsigned>& namedInputs, const BodyLookup& body, InteractivePhysics& physics);
    void compileCondition(Rule& rule, const std::string& source);
    void compileActions(Rule& rule, const std::string& source, const BodyLookup& body, InteractivePhysics& physics, const Scene& scene, int frame, const BindClip& bindClip);
    bool evaluate();
};
