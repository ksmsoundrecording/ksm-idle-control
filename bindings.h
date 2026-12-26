// Reads the game's own control bindings (controls.sii) and evaluates them against the state of keyboard, mouse,
// wheels and gamepads, so the plugin follows whatever the player bound to the cruise control - also combinations
// such as  modifier(shift_only, keyboard.up?0)  or  long_press(joy.b3?0) | joy2.pov1_up?0
#pragma once
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ctl {

const int kJoys = 6, kAxes = 10;        // joy, joy2 .. joy6 ; x y z rx ry rz sl1 sl2 lt rt

struct JoyState { unsigned char button[128]; unsigned pov[4]; float axis[kAxes]; };
struct InputState {
    unsigned char key[256];             // indexed by DirectInput scan code
    unsigned char mouse[8];             // left, right, middle
    int wheel;                          // +1 / -1 for one tick after a wheel notch
    JoyState joy[kJoys];
    void Clear() { memset(this, 0, sizeof(*this)); for (auto& j : joy) for (auto& p : j.pov) p = 0xFFFFFFFFu; }
};

struct DeviceRef { std::string slot, kind, id; };       // "joy2", "di8" / "xinput" / "sys" / "fusion", GUID or name

inline int JoySlot(const std::string& d) {
    if (d.compare(0, 3, "joy") != 0) return -1;
    if (d.size() == 3) return 0;
    int n = atoi(d.c_str() + 3);
    return (n >= 2 && n <= kJoys) ? n - 1 : -1;
}

inline int KeyCode(const std::string& n) {
    static const std::map<std::string, int> keys = [] {
        std::map<std::string, int> m;
        const struct { const char* name; int code; } t[] = {
            {"esc",1},{"key1",2},{"key2",3},{"key3",4},{"key4",5},{"key5",6},{"key6",7},{"key7",8},{"key8",9},{"key9",10},{"key0",11},
            {"minus",12},{"equal",13},{"backspace",14},{"tab",15},{"q",16},{"w",17},{"e",18},{"r",19},{"t",20},{"y",21},{"u",22},{"i",23},{"o",24},{"p",25},
            {"lbracket",26},{"rbracket",27},{"enter",28},{"lctrl",29},{"a",30},{"s",31},{"d",32},{"f",33},{"g",34},{"h",35},{"j",36},{"k",37},{"l",38},
            {"semicolon",39},{"apostrophe",40},{"grave",41},{"lshift",42},{"bslash",43},{"backslash",43},{"z",44},{"x",45},{"c",46},{"v",47},{"b",48},{"n",49},{"m",50},
            {"comma",51},{"period",52},{"slash",53},{"rshift",54},{"nummultiply",55},{"lalt",56},{"space",57},{"caps",58},
            {"f1",59},{"f2",60},{"f3",61},{"f4",62},{"f5",63},{"f6",64},{"f7",65},{"f8",66},{"f9",67},{"f10",68},{"numlock",69},{"scrollock",70},
            {"num7",71},{"num8",72},{"num9",73},{"numminus",74},{"num4",75},{"num5",76},{"num6",77},{"numplus",78},{"num1",79},{"num2",80},{"num3",81},{"num0",82},{"numperiod",83},
            {"prtscr",183},{"f11",87},{"f12",88},{"f13",100},{"f14",101},{"f15",102},{"numequals",141},{"numenter",156},{"rctrl",157},{"numslash",181},{"ralt",184},
            {"pause",197},{"home",199},{"uarrow",200},{"pgup",201},{"larrow",203},{"rarrow",205},{"end",207},{"darrow",208},{"pgdn",209},{"ins",210},{"del",211},
            {"win1",219},{"lcmd",219},{"win2",220},{"rcmd",220},{"win3",221} };
        for (auto& e : t) m[e.name] = e.code;
        return m;
    }();
    auto it = keys.find(n);
    if (it != keys.end()) return it->second;
    if (n.size() == 3 && n[0] == 'x') { char* end; long v = strtol(n.c_str() + 1, &end, 16); if (!*end && v > 0 && v < 256) return (int)v; }  // unnamed keys: x56
    return -1;
}

enum Op { CONST_, KEY, MOUSEB, WHEEL, JOYB, POV, AXIS, NOT, NEG, OR, AND, ADD, SUB, MUL, LONGPRESS, SHORTPRESS, BOTH, GTE, LTE, SEL, ABS, FIRST };

struct Node {
    Op op = CONST_;
    float value = 0;
    int a = 0, b = 0;                   // key code / device slot and index
    std::vector<std::unique_ptr<Node>> kid;
    bool down = false; unsigned long long since = 0;    // long/short press
};

inline float Eval(Node& n, const InputState& s, unsigned long long now) {
    auto K = [&](size_t i) { return i < n.kid.size() ? Eval(*n.kid[i], s, now) : 0.f; };
    switch (n.op) {
    case CONST_: return n.value;
    case KEY:    return s.key[n.a] & 0x80 ? 1.f : 0.f;
    case MOUSEB: return s.mouse[n.a] & 0x80 ? 1.f : 0.f;
    case WHEEL:  return s.wheel == n.a ? 1.f : 0.f;
    case JOYB:   return s.joy[n.a].button[n.b] & 0x80 ? 1.f : 0.f;
    case POV: {                         // b = pov number * 4 + direction (0 up, 1 right, 2 down, 3 left); diagonals count for both
        unsigned v = s.joy[n.a].pov[n.b / 4];
        if ((v & 0xFFFF) == 0xFFFF) return 0;
        int diff = std::abs((int)v - (n.b % 4) * 9000); if (diff > 18000) diff = 36000 - diff;
        return diff <= 4500 ? 1.f : 0.f;
    }
    case AXIS:   return s.joy[n.a].axis[n.b];
    case NOT:    return K(0) > 0.5f ? 0.f : 1.f;
    case NEG:    return -K(0);
    case OR:     { float x = K(0), y = K(1); return x > y ? x : y; }
    case AND:    { float x = K(0), y = K(1); return x < y ? x : y; }
    case ADD:    return K(0) + K(1);
    case SUB:    return K(0) - K(1);
    case MUL:    return K(0) * K(1);
    case LONGPRESS:
        if (K(0) > 0.5f) { if (!n.down) { n.down = true; n.since = now; } return now - n.since >= 500 ? 1.f : 0.f; }
        n.down = false; return 0;
    case SHORTPRESS:
        if (K(0) > 0.5f) { if (!n.down) { n.down = true; n.since = now; } return 0; }
        if (n.down) { n.down = false; return now - n.since < 500 ? 1.f : 0.f; }
        return 0;
    case BOTH:   { float m = K(0), x = K(1); return m > 0.5f ? x : 0.f; }        // modifier(mod, input)
    case GTE:    return K(0) >= K(1) ? 1.f : 0.f;
    case LTE:    return K(0) <= K(1) ? 1.f : 0.f;
    case SEL:    { float c = K(0), x = K(1), y = K(2); return c > 0.5f ? x : y; }
    case ABS:    return std::fabs(K(0));
    case FIRST:  return K(0);
    }
    return 0;
}

class Controls {
public:
    std::vector<DeviceRef> devices;
    std::map<std::string, std::string> mixes;

    // text = contents of controls.sii
    void Load(const std::string& text) {
        devices.clear(); mixes.clear();
        size_t pos = 0;
        while (pos < text.size()) {
            size_t end = text.find('\n', pos); if (end == std::string::npos) end = text.size();
            std::string line = text.substr(pos, end - pos); pos = end + 1;
            size_t q = line.find("\"device "), m = line.find("\"mix ");
            size_t open = line.find('`'), close = line.rfind('`');
            if (open == std::string::npos || close <= open) continue;
            std::string body = line.substr(open + 1, close - open - 1);
            if (q != std::string::npos && q < open) {
                DeviceRef d; d.slot = Word(line, q + 8);
                size_t dot = body.find('.');
                if (dot == std::string::npos) continue;
                d.kind = body.substr(0, dot); d.id = body.substr(dot + 1);
                devices.push_back(d);
            } else if (m != std::string::npos && m < open) mixes[Word(line, m + 5)] = body;
        }
    }

    // compiled expression of one mix (never null)
    std::unique_ptr<Node> Compile(const std::string& mix) const { return CompileMix(mix, 0); }

    // does this mix refer to a real key or button (directly or through other mixes)?
    static bool UsesHardware(const Node& n) {
        if (n.op >= KEY && n.op <= AXIS) return true;
        for (auto& k : n.kid) if (UsesHardware(*k)) return true;
        return false;
    }

private:
    static std::string Word(const std::string& s, size_t from) { size_t e = s.find_first_of(" `", from); return s.substr(from, e == std::string::npos ? std::string::npos : e - from); }

    std::unique_ptr<Node> CompileMix(const std::string& name, int depth) const {
        auto it = mixes.find(name);
        if (it == mixes.end() || depth > 8) return std::unique_ptr<Node>(new Node());
        Parser p{ this, it->second.c_str(), depth };
        auto n = p.Sum();
        return n ? std::move(n) : std::unique_ptr<Node>(new Node());
    }

    struct Parser {
        const Controls* c; const char* s; int depth;
        typedef std::unique_ptr<Node> P;
        void Skip() { while (*s == ' ' || *s == '\t') s++; }
        bool Take(char ch) { Skip(); if (*s != ch) return false; s++; return true; }
        static P Make(Op op, P a, P b = P()) { P n(new Node()); n->op = op; if (a) n->kid.push_back(std::move(a)); if (b) n->kid.push_back(std::move(b)); return n; }

        P Sum() {                                                 // | || + -   (lowest)
            P left = Product();
            for (;;) {
                Skip();
                if (*s == '|') { s++; if (*s == '|') s++; left = Make(OR, std::move(left), Product()); }
                else if (*s == '+') { s++; left = Make(ADD, std::move(left), Product()); }
                else if (*s == '-') { s++; left = Make(SUB, std::move(left), Product()); }
                else return left;
            }
        }
        P Product() {                                             // & && *
            P left = Unary();
            for (;;) {
                Skip();
                if (*s == '&') { s++; if (*s == '&') s++; left = Make(AND, std::move(left), Unary()); }
                else if (*s == '*') { s++; left = Make(MUL, std::move(left), Unary()); }
                else return left;
            }
        }
        P Unary() {
            if (Take('!')) return Make(NOT, Unary());
            if (Take('-')) return Make(NEG, Unary());
            return Primary();
        }
        P Primary() {
            Skip();
            if (Take('(')) { P n = Sum(); Take(')'); return n; }
            const char* start = s;
            while ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_' || *s == '.') s++;
            std::string word(start, s);
            if (word.empty()) { if (*s) s++; return P(new Node()); }
            if (word[0] >= '0' && word[0] <= '9') { P n(new Node()); n->value = (float)atof(word.c_str()); return n; }
            if (Take('(')) {                                      // function
                std::vector<P> args;
                if (!Take(')')) { do args.push_back(Sum()); while (Take(',')); Take(')'); }
                Op op = word == "long_press" ? LONGPRESS : word == "short_press" ? SHORTPRESS : word == "modifier" ? BOTH : word == "gte" ? GTE :
                        word == "lte" ? LTE : word == "sel" ? SEL : word == "abs" ? ABS : FIRST;
                P n(new Node()); n->op = op; for (auto& a : args) n->kid.push_back(std::move(a));
                return n;
            }
            float fallback = 0;
            if (*s == '?') { s++; char* e; fallback = (float)strtod(s, &e); s = e; }
            size_t dot = word.find('.');
            if (dot == std::string::npos) return c->CompileMix(word, depth + 1);      // reference to another mix
            return Input(word.substr(0, dot), word.substr(dot + 1), fallback);
        }
        static P Input(const std::string& dev, const std::string& name, float fallback) {
            P n(new Node()); n->value = fallback;
            auto leaf = [&](Op op, int a, int b) { n->op = op; n->a = a; n->b = b; };
            if (dev == "keyboard") { int k = KeyCode(name); if (k >= 0) leaf(KEY, k, 0); }
            else if (dev == "mouse") {
                if (name == "button_left") leaf(MOUSEB, 0, 0); else if (name == "button_right") leaf(MOUSEB, 1, 0); else if (name == "button_middle") leaf(MOUSEB, 2, 0);
                else if (name == "wheel_up") leaf(WHEEL, 1, 0); else if (name == "wheel_down") leaf(WHEEL, -1, 0);
            } else {
                int j = JoySlot(dev);
                if (j < 0) return n;                              // semantical.* and others: not readable, keep the default
                static const char* axes[kAxes] = { "x", "y", "z", "rx", "ry", "rz", "sl1", "sl2", "lt", "rt" };
                if (name.size() > 1 && name[0] == 'b' && name[1] >= '0' && name[1] <= '9') { int b = atoi(name.c_str() + 1) - 1; if (b >= 0 && b < 128) leaf(JOYB, j, b); }
                else if (name.compare(0, 3, "pov") == 0 && name.size() > 5 && name[4] == '_') {
                    int num = name[3] - '1'; std::string d = name.substr(5);
                    int dir = d == "up" ? 0 : d == "right" ? 1 : d == "down" ? 2 : d == "left" ? 3 : -1;
                    if (num >= 0 && num < 4 && dir >= 0) leaf(POV, j, num * 4 + dir);
                } else for (int i = 0; i < kAxes; i++) if (name == axes[i]) leaf(AXIS, j, i);
            }
            return n;
        }
    };
};

}  // namespace ctl
