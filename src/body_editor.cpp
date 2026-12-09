#include "body_editor.hpp"
#include "bitgui/display_space.hpp"
#include "bitgui/numeric_hud_menu.hpp"
#include "mesh_edit.hpp"
#include <algorithm>
#include <cmath>

using Shape = BodySettings::Shape;
using V = BodySettings::Vector;
namespace {
constexpr const char *shapes[] = {"Box", "Sphere", "Capsule", "Cylinder", "Plane"};
constexpr const char *bodies[] = {"static", "kinematic", "dynamic", "switchable", "none"};
constexpr bitgui::Color cyan{.18f, .9f, .93f}, orange{1, .65f, .15f};
} // namespace
BodyEditor::BodyEditor(const Object &node, const BodySettings *inherited) : name(node.name) {
    fitted = {.01f, .01f, .01f};
    for (const auto &batch : node.batches)
        for (const auto &vertex : batch.vertices)
            for (int i = 0; i < 3; ++i)
                fitted[i] = std::clamp(std::max(fitted[i], 2 * std::abs(vertex.position[i])), .001f, 1000.f);
    if (inherited)
        draft = *inherited;
    else {
        draft.body = "none";
        draft.size = fitted;
    }
    applied = draft;
    if (draft.body == "none")
        show(Page::body);
}
void BodyEditor::fitShape() {
    draft.size = fitted;
    if (draft.shape == Shape::sphere)
        draft.size[0] = *std::max_element(fitted.begin(), fitted.end()) * .5f;
    if (draft.shape == Shape::cylinder || draft.shape == Shape::capsule) {
        draft.size[0] = std::max(fitted[0], fitted[2]) * .5f;
        if (draft.shape == Shape::capsule)
            draft.size[1] = std::max(.001f, fitted[1] - 2 * draft.size[0]);
    }
}
void BodyEditor::show(Page next) {
    page = next;
    cursor = 0;
    pad.reset();
    error.clear();
}
float BodyEditor::value(Field f) const {
    if (f <= Field::sizeZ)
        return draft.size[int(f)];
    if (f == Field::friction)
        return draft.effectiveFriction();
    if (f == Field::bounce)
        return draft.effectiveRestitution();
    if (f == Field::density)
        return draft.effectiveDensity();
    if (f >= Field::spinX) return draft.angularVelocity.value_or(V{})[int(f) - int(Field::spinX)];
    if (f >= Field::velocityX) return draft.velocity.value_or(V{})[int(f) - int(Field::velocityX)];
    return draft.push.value_or(V{})[int(f) - int(Field::pushX)];
}
void BodyEditor::set(Field f, float v) {
    auto before = draft;
    if (f <= Field::sizeZ)
        draft.size[int(f)] = v;
    else if (f == Field::friction)
        draft.friction = v;
    else if (f == Field::bounce)
        draft.restitution = v;
    else if (f == Field::density)
        draft.density = v;
    else if (f >= Field::velocityX) {
        const bool spin = f >= Field::spinX;
        auto& motion = spin ? draft.angularVelocity : draft.velocity;
        auto vector = motion.value_or(V{});
        vector[int(f) - int(spin ? Field::spinX : Field::velocityX)] = v;
        motion = vector; // An explicit zero overrides an inherited launch.
    } else {
        auto vec = draft.push.value_or(V{});
        vec[int(f) - int(Field::pushX)] = v;
        draft.push = vec == V{} ? std::optional<V>{} : std::optional<V>{vec};
    }
    try {
        draft.validate();
        error.clear();
    } catch (const std::exception &e) {
        draft = before;
        error = e.what();
    }
}
std::vector<BodyEditor::Row> BodyEditor::rows() const {
    std::vector<Row> r;
    auto row = [&](std::string s) { r.push_back({std::move(s), {}}); };
    auto field = [&](std::string s, Field f) {
        r.push_back({s + "   " + bitgui::formatHudNumber(value(f)), f});
    };
    switch (page) {
    case Page::main:
        row("Body   " + draft.body);
        if (draft.body != "none") {
            row(std::string("Shape   ") + shapes[int(draft.shape)]);
            if (draft.shape != Shape::plane)
                row("Dimensions");
            row("Properties");
            if (draft.body == "dynamic" || draft.body == "switchable")
                row("Push");
            if (draft.body == "dynamic") row("Starting motion");
            if (draft.supportsSensor()) r.push_back({draft.isSensor() ? "Sensor   On" : "Sensor   Off", {}, true});
        }
        break;
    case Page::body:
        for (auto b : bodies)
            row(b);
        row("Back");
        break;
    case Page::shape:
        for (auto s : shapes)
            row(s);
        row("Back");
        break;
    case Page::size:
        field(draft.shape == Shape::box ? "Width X" : "Radius", Field::sizeX);
        if (draft.shape != Shape::sphere)
            field(draft.shape == Shape::capsule ? "Cylinder height" : "Height Y", Field::sizeY);
        if (draft.shape == Shape::box)
            field("Depth Z", Field::sizeZ);
        row("Fit to mesh");
        row("Back");
        break;
    case Page::properties:
        field("Friction", Field::friction);
        field("Bounce", Field::bounce);
        field("Density", Field::density);
        row("Back");
        break;
    case Page::motion:
        field("Velocity X", Field::velocityX);
        field("Velocity Y", Field::velocityY);
        field("Velocity Z", Field::velocityZ);
        field("Spin X", Field::spinX);
        field("Spin Y", Field::spinY);
        field("Spin Z", Field::spinZ);
        row("Back");
        break;
    case Page::push:
        field("X", Field::pushX);
        field("Y", Field::pushY);
        field("Z", Field::pushZ);
        row(draft.localPush ? "Axes   local" : "Axes   world");
        row("Back");
        break;
    }
    return r;
}
BodyEditor::Action BodyEditor::activate() {
    auto r = rows().at(cursor);
    if (r.field) {
        pad.emplace(value(*r.field));
        error.clear();
    } else if (r.label == "Back")
        show(Page::main);
    else if (page == Page::body) {
        draft.body = bodies[cursor];
        if (draft.isSensor() && !draft.supportsSensor()) draft.sensorOverride = false;
        if (draft.body != "dynamic") {
            draft.velocity.reset();
            draft.angularVelocity.reset();
        }
        if (draft.body == "static" || draft.body == "kinematic")
            draft.push.reset();
        show(Page::main);
    } else if (page == Page::shape) {
        auto s = Shape(cursor);
        if (s != draft.shape) {
            draft.shape = s;
            if (draft.isSensor() && !draft.supportsSensor()) draft.sensorOverride = false;
            fitShape();
        }
        show(Page::main);
    } else if (page == Page::main) {
        if (cursor == 0)
            show(Page::body);
        else if (cursor == 1)
            show(Page::shape);
        else if (r.label == "Dimensions")
            show(Page::size);
        else if (r.label == "Properties")
            show(Page::properties);
        else if (r.sensorToggle)
            draft.sensorOverride = !draft.isSensor();
        else if (r.label == "Starting motion")
            show(Page::motion);
        else
            show(Page::push);
    } else if (page == Page::size)
        fitShape();
    else if (page == Page::push)
        draft.localPush = !draft.localPush;
    return Action::stay;
}
void BodyEditor::finishNumber(bitgui::NumberPad::Action a) {
    if (a == bitgui::NumberPad::Action::cancel) {
        pad.reset();
        error.clear();
    }
    if (a == bitgui::NumberPad::Action::accept) {
        if (auto n = pad->number()) {
            set(*rows()[cursor].field, *n);
            if (error.empty())
                pad.reset();
        } else
            error = "Enter a finite number";
    }
}
// A modal editor consumes input even outside its panel. Window and app events
// still go through the main dispatcher.
std::optional<BodyEditor::Action> BodyEditor::handleInput(const SDL_Event& e, const bitgui::DisplaySpace& space) {
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        finger.reset();
        cancelPointer();
        return {};
    }
    if (e.type < SDL_EVENT_KEY_DOWN || e.type >= SDL_EVENT_USER) return {};
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) return key(e.key.key);
    if (e.type >= SDL_EVENT_FINGER_DOWN && e.type <= SDL_EVENT_FINGER_CANCELED) {
        const auto& f = e.tfinger;
        if (f.touchID == SDL_MOUSE_TOUCHID || f.touchID == SDL_PEN_TOUCHID) return Action::stay;
        const auto id = std::make_pair(f.touchID, f.fingerID);
        const bool down = e.type == SDL_EVENT_FINGER_DOWN, up = e.type == SDL_EVENT_FINGER_UP;
        if (down && !finger) finger = id;
        if (finger != id) return Action::stay;
        if (up || e.type == SDL_EVENT_FINGER_CANCELED) finger.reset();
        if (e.type == SDL_EVENT_FINGER_CANCELED) {
            cancelPointer();
            return Action::stay;
        }
        return pointer(int(f.x * space.width), space.height - 1 - int(f.y * space.height), down, up);
    }
    if (!finger && e.type == SDL_EVENT_MOUSE_MOTION && e.motion.which != SDL_TOUCH_MOUSEID)
        return pointer(space.inputX(e.motion.x), space.inputY(e.motion.y), false, false);
    if (!finger && (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
        e.button.which != SDL_TOUCH_MOUSEID && e.button.button == SDL_BUTTON_LEFT)
        return pointer(space.inputX(e.button.x), space.inputY(e.button.y),
                       e.type == SDL_EVENT_MOUSE_BUTTON_DOWN, e.type == SDL_EVENT_MOUSE_BUTTON_UP);
    return Action::stay;
}

BodyEditor::Action BodyEditor::key(SDL_Keycode k) {
    if (k == SDLK_X) return Action::close;
    if (pad) {
        finishNumber(pad->key(k));
        return Action::stay;
    }
    if (k == SDLK_ESCAPE) {
        if (page == Page::main)
            return Action::close;
        show(Page::main);
    }
    auto n = rows().size();
    if (k == SDLK_UP)
        cursor = (cursor + n - 1) % n;
    if (k == SDLK_DOWN)
        cursor = (cursor + 1) % n;
    if (k == SDLK_RETURN || k == SDLK_KP_ENTER)
        return activate();
    return Action::stay;
}
bitgui::CalloutRow BodyEditor::rowBox(int i) const {
    return {panel.x, panel.y - (i + 1) * rowHeight, panel.width, rowHeight};
}
bitgui::CalloutRow BodyEditor::closeBox() const {
    const int side = std::min(panel.width, panel.height);
    return {panel.x + panel.width - side, panel.y, side, panel.height};
}
void BodyEditor::layout(int w, int h, const Matrix &pose, const Camera &cam) {
    world = pose;
    worldClip = compose(cam.projection, cam.view);
    clip = compose(worldClip, world);
    Matrix axes = draft.localPush ? world : identityMatrix;
    for (int i = 0; i < 3; ++i)
        axes[12 + i] = world[12 + i];
    pushView = compose(cam.view, axes);
    projection = cam.projection;
    auto pushClip = compose(projection, pushView);
    auto push = draft.push.value_or(V{});
    pushTip = projectMeshPoint(push, pushClip, {0, 0, w, h});
    if (!dragPush)
        pushDepth = pushClip[15] + pushClip[3] * push[0] + pushClip[7] * push[1] + pushClip[11] * push[2];
    view = {0, 0, w, h};
    auto origin = projectMeshPoint({}, clip, view);
    int pw = std::min(184, w);
    rowHeight = std::clamp((h - 24) / 9, 1, 36);
    int x = origin ? int(origin->x) + (origin->x + 80 + pw < w ? 80 : -80 - pw) : 6;
    x = std::clamp(x, 0, std::max(0, w - pw));
    int top = std::clamp(origin ? int(origin->y) + 3 * rowHeight : h - 4, std::min(h, 8 * rowHeight), h);
    panel = {std::max(0, x), top - rowHeight, pw, rowHeight};
    keypad = {panel.x, panel.y - 5 * rowHeight, pw, 4 * rowHeight};
    handles = {};
    if (pad || (page != Page::size && page != Page::push))
        return;
    if (page == Page::size) {
        int count = draft.shape == Shape::box ? 3 : draft.shape == Shape::sphere ? 1 : 2;
        for (int i = 0; i < count; ++i) {
            V tip{};
            tip[i] = draft.size[i] * (draft.shape == Shape::box || i == 1 ? .5f : 1.f);
            handles[i] = projectMeshPoint(tip, clip, view);
        }
    } else {
        V tip = draft.push.value_or(V{});
        const auto &m = pushClip;
        // Keep component handles separated even for a zero impulse.
        for (int i = 0; i < 3; ++i) {
            auto p = tip;
            p[i] += .3f;
            handles[i] = projectMeshPoint(p, m, view);
        }
    }
}
void BodyEditor::draw(bitgui::Canvas &c) {
    outline.clear();
    auto segment = [&](V a, V b, bitgui::Color color = cyan) {
        auto p = projectMeshPoint(a, clip, view), q = projectMeshPoint(b, clip, view);
        if (p && q) {
            c.line(p->x, p->y, q->x, q->y, 1.5f, color);
            outline.emplace_back(*p, *q);
            if(!pad && page==Page::main && draft.shape!=Shape::plane)
                c.strokeTooltip(p->x,p->y,q->x,q->y,9,"Edit collider dimensions");
        }
    };
    if (draft.body != "none") {
        const auto &s = draft.size;
        if (draft.shape == Shape::box || draft.shape == Shape::plane) {
            V half = draft.shape == Shape::box ? V{s[0] / 2, s[1] / 2, s[2] / 2}
                                               : V{fitted[0] / 2, 0, fitted[2] / 2};
            for (int i = 0; i < 8; ++i) {
                V p{};
                for (int a = 0; a < 3; ++a)
                    p[a] = (i & (1 << a)) ? half[a] : -half[a];
                for (int a = 0; a < 3; ++a)
                    if (!(i & (1 << a))) {
                        auto q = p;
                        q[a] = half[a];
                        segment(p, q);
                    }
            }
        } else {
            auto circle = [&](int a, int b, float y, float begin, float end) {
                V prev{};
                for (int j = 0; j <= 32; ++j) {
                    float t = begin + (end - begin) * j / 32;
                    V p{0, y, 0};
                    p[a] += s[0] * std::cos(t);
                    p[b] += s[0] * std::sin(t);
                    if (j)
                        segment(prev, p);
                    prev = p;
                }
            };
            constexpr float pi = 3.14159265f;
            if (draft.shape == Shape::sphere) {
                circle(0, 1, 0, 0, 2 * pi);
                circle(0, 2, 0, 0, 2 * pi);
                circle(2, 1, 0, 0, 2 * pi);
            } else
                for (float sign : {-1.f, 1.f}) {
                    float y = sign * s[1] / 2;
                    circle(0, 2, y, 0, 2 * pi);
                    for (int a : {0, 2}) {
                        V p{0, y, 0};
                        p[a] = sign * s[0];
                        auto q = p;
                        q[1] = -y;
                        segment(p, q);
                        if (draft.shape == Shape::capsule)
                            circle(a, 1, y, 0, sign * pi);
                    }
                }
        }
        if (draft.push || page == Page::push) {
            auto p = projectMeshPoint({}, clip, view), q = pushTip;
            if (p && q) {
                c.line(p->x, p->y, q->x, q->y, 2, orange);
                if(!pad && (page==Page::main || page==Page::push))
                    c.tooltip(int(q->x)-10,int(q->y)-10,21,21,"Drag to edit push velocity");
                if (page == Page::push)
                    c.rect(int(q->x) - 4, int(q->y) - 4, 9, 9, orange);
                float x = q->x - p->x, y = q->y - p->y, n = std::hypot(x, y);
                if (n > 1) {
                    x /= n;
                    y /= n;
                    for (float side : {-1.f, 1.f})
                        c.line(q->x, q->y, q->x - 8 * x + side * 4 * y, q->y - 8 * y - side * 4 * x, 2,
                               orange);
                }
            }
        }
    }
    for (int i = 0; i < 3; ++i)
        if (auto p = handles[i]) {
            if(!pad) c.tooltip(int(p->x)-14,int(p->y)-14,29,29,std::string("Drag ")+"XYZ"[i]+" handle");
            c.rect(int(p->x) - 5, int(p->y) - 5, 10, 10, orange);
            bitgui::drawBdfLine(c, std::string(1, "XYZ"[i]), int(p->x) + 7, view.width, int(p->y), orange);
        }
    const auto close = closeBox();
    bitgui::HudControl({panel.x, panel.y, panel.width-close.width, panel.height}).button(c, "Physics | " + name);
    bitgui::HudControl(close).closeButton(c, "Close physics editor (X)");
    auto r = rows();
    if (pad) {
        bitgui::HudControl(rowBox(0)).button(c, pad->value());
        pad->draw(c, keypad);
    } else
        for (size_t i = 0; i < r.size(); ++i) {
            const auto bounds = rowBox(int(i));
            bitgui::HudControl(bounds).choice(c, r[i].label, i == cursor, r[i].label == "Back");
            if (r[i].sensorToggle)
                c.tooltip(bounds.x,bounds.y,bounds.width,bounds.height,"Detect overlaps and let bodies pass through");
            if (page == Page::motion && r[i].field)
                c.tooltip(bounds.x,bounds.y,bounds.width,bounds.height,*r[i].field >= Field::spinX ?
                    "Initial rotation about a world axis (radians/s)" : "Initial world velocity (units/s)");
        }
    if (!error.empty())
        bitgui::drawCalloutColumn(c, {error}, view.width, view.height, 0, bitgui::CalloutAnchor::center,
                                  view.width - 8);
}
BodyEditor::Action BodyEditor::pointer(int x, int y, bool down, bool up) {
    bool overPanel = panel.contains(x, y) || (pad && keypad.contains(x, y));
    int hit = -1;
    auto count = rows().size();
    for (size_t i = 0; i < count; ++i)
        if (rowBox(int(i)).contains(x, y))
            hit = int(i);
    overPanel |= hit >= 0;
    if (dragPush) {
        try {
            auto delta = viewPlaneMove(pushView, projection, pushDepth, 2 * (x - startX) / view.width,
                                       2 * (y - startY) / view.height);
            auto vec = initialPush;
            for (int i = 0; i < 3; ++i)
                vec[i] = std::clamp(vec[i] + delta[i], -100.f, 100.f);
            draft.push = vec;
        } catch (const std::exception &e) {
            error = e.what();
        }
        if (up)
            dragPush = false;
        return Action::stay;
    }
    if (!overPanel && down && !pad && pushTip && (page == Page::push || (page == Page::main && draft.push)) &&
        std::hypot(pushTip->x - x, pushTip->y - y) < 10) {
        show(Page::push);
        startX = x;
        startY = y;
        initialPush = draft.push.value_or(V{});
        dragPush = true;
        return Action::stay;
    }
    if (!overPanel && down && !pad && page == Page::main && draft.shape != Shape::plane) {
        for (auto [a, b] : outline) {
            float vx = b.x - a.x, vy = b.y - a.y, len = vx * vx + vy * vy;
            float t = len ? std::clamp(((x - a.x) * vx + (y - a.y) * vy) / len, 0.f, 1.f) : 0.f;
            if (std::hypot(a.x + t * vx - x, a.y + t * vy - y) < 9) {
                show(Page::size);
                return Action::stay;
            }
        }
    }
    if (dragAxis >= 0) {
        if (!down) {
            auto f = Field((page == Page::size ? int(Field::sizeX) : int(Field::pushX)) + dragAxis);
            float n = dx * dx + dy * dy;
            if (n > 1.e-6f)
                set(f, startValue + ((x - startX) * dx + (y - startY) * dy) / n);
        }
        if (up)
            dragAxis = -1;
        return Action::stay;
    }
    if (!overPanel && down && !pad)
        for (int i = 0; i < 3; ++i)
            if (auto p = handles[i]; p && std::hypot(p->x - x, p->y - y) < 14) {
                V base{};
                Matrix m = clip;
                float factor = 1;
                if (page == Page::size) {
                    factor = draft.shape == Shape::box || i == 1 ? .5f : 1.f;
                    base[i] = draft.size[i] * factor;
                } else {
                    base = draft.push.value_or(V{});
                    base[i] += .3f;
                    if (!draft.localPush) {
                        m = identityMatrix;
                        for (int k = 0; k < 3; ++k)
                            m[12 + k] = world[12 + k];
                        m = compose(worldClip, m);
                    }
                }
                base[i] += .01f * factor;
                if (auto q = projectMeshPoint(base, m, view)) {
                    dx = (q->x - p->x) * 100;
                    dy = (q->y - p->y) * 100;
                    dragAxis = i;
                    startX = x;
                    startY = y;
                    startValue = page == Page::size ? draft.size[i] : draft.push.value_or(V{})[i];
                }
                return Action::stay;
            }
    constexpr int closeTarget = -2;
    if (down && closeBox().contains(x,y)) {
        pressed = closeTarget;
        return Action::stay;
    }
    if (pressed == closeTarget) {
        if (up) {
            pressed = -1;
            if (closeBox().contains(x,y)) return Action::close;
        }
        return Action::stay;
    }
    if (pad) {
        if (up)
            finishNumber(pad->press(x, y, keypad));
        return Action::stay;
    }
    if (down)
        pressed = hit;
    if (up && hit >= 0 && hit == pressed) {
        pressed = -1;
        cursor = size_t(hit);
        return activate();
    }
    return Action::stay;
}
