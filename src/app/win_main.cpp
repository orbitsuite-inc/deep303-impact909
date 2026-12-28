// DEEP-303 v1.0 - Acid Bassline Synthesizer  |  Link 1.1 - native Win32 front end (WinMain, linked with -mwindows).
// Owns the synth engine, the WinMM waveOut driver and the MIDI device manager,
// and wires the faceplate controls, the 16-step grid and the keyboard to them.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include "deep303_engine.h"
#include "pulse.h"
#include "gui_faceplate.h"
#include "waveout_driver.h"
#include "../midi/midi_device_manager.h"
#include "../midi/midi_parser.h"
#include "../rt/messages.h"
#include "../seq/edit_history.h"
#include "../seq/pattern.h"
#include "../seq/presets.h"
#include "../seq/random_pattern.h"
#include "../seq/tap_tempo.h"

namespace {

constexpr char kWindowTitle[] = "DEEP-303 v1.0 - Acid Bassline Synthesizer  |  Link 1.1";
constexpr char kWindowClass[] = "Deep303MainWindow";
constexpr int kWidth = 1120;
constexpr int kHeight = 626;
constexpr UINT_PTR kRedrawTimerId = 1;
constexpr UINT kRedrawIntervalMs = 33;

constexpr int kGridLeft = 96;
constexpr int kGridTop = 340;
constexpr int kCellWidth = 63;
constexpr int kCellHeight = 144;
constexpr int kGridVisibleColumns = 16;
static_assert(static_cast<std::size_t>(kGridVisibleColumns) == deep303::gui::kGridColumns,
              "grid column count must match the faceplate design");

constexpr int kKnobRadius = 30;
constexpr int kKnobCenterY = 208;
constexpr int kKnobFirstX = 80;
constexpr int kKnobSpacing = 120;
constexpr int kKnobDragPixels = 200;
constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

constexpr int kAuditionBaseNote = 48;
constexpr int kAuditionVelocity = 100;
constexpr double kMinBpm = 20.0;
constexpr double kMaxBpm = 300.0;
constexpr double kBpmStep = 1.0;
constexpr double kMinSwing = 0.0;
constexpr double kMaxSwing = 0.5;
constexpr double kSwingStep = 0.02;
constexpr std::size_t kBankCount = 4;

constexpr std::array<const char*, 12> kNoteNames = {{"C", "C#", "D", "D#", "E", "F",
                                                     "F#", "G", "G#", "A", "A#", "B"}};

enum class Btn : std::uint8_t {
    Play,
    BpmDown,
    BpmUp,
    Tap,
    SwingDown,
    SwingUp,
    Bank0,
    Bank1,
    Bank2,
    Bank3,
    Randomize,
    Undo,
    Clear,
    Export,
    MidiIn,
    Wave
};

struct ButtonSpec {
    Btn id;
    const char* label;
    int x;
    int y;
    int w;
    int h;
};

constexpr std::array<ButtonSpec, 16> kButtons = {{
    {Btn::Play, "PLAY", 190, 14, 88, 40},
    {Btn::BpmDown, "-", 290, 14, 38, 40},
    {Btn::BpmUp, "+", 422, 14, 38, 40},
    {Btn::Tap, "TAP", 465, 14, 49, 40},
    {Btn::SwingDown, "-", 523, 14, 38, 40},
    {Btn::SwingUp, "+", 661, 14, 38, 40},
    {Btn::Bank0, "A1", 719, 14, 48, 40},
    {Btn::Bank1, "A2", 773, 14, 48, 40},
    {Btn::Bank2, "A3", 827, 14, 48, 40},
    {Btn::Bank3, "A4", 881, 14, 48, 40},
    {Btn::Randomize, "RANDOM", 565, 84, 108, 32},
    {Btn::Undo, "UNDO", 679, 84, 76, 32},
    {Btn::Clear, "CLEAR", 761, 84, 76, 32},
    {Btn::Export, "WAV EXPORT", 971, 84, 133, 32},
    {Btn::MidiIn, "MIDI IN", 843, 84, 122, 32},
    {Btn::Wave, "SAW", 172, 84, 101, 32}
}};

struct KnobSpec {
    const char* label;
    deep303::EngineParam param;
    double value;
};

constexpr std::array<KnobSpec, deep303::gui::kKnobCount> kKnobSpecs = {{
    {"TUNING", deep303::EngineParam::Tuning, 0.5},
    {"CUTOFF", deep303::EngineParam::Cutoff, 0.45},
    {"RESO", deep303::EngineParam::Resonance, 0.6},
    {"ENV MOD", deep303::EngineParam::EnvMod, 0.6},
    {"DECAY", deep303::EngineParam::Decay, 0.4},
    {"ACCENT", deep303::EngineParam::Accent, 0.7},
    {"OVERDRIVE", deep303::EngineParam::Overdrive, 0.2},
    {"DELAY MIX", deep303::EngineParam::DelayMix, 0.25},
    {"DELAY FB", deep303::EngineParam::DelayFeedback, 0.35}
}};

struct KeyMap {
    int vk;
    int semitone;
};

constexpr std::array<KeyMap, 24> kKeyMap = {{
    {'Z', 0}, {'S', 1}, {'X', 2}, {'D', 3}, {'C', 4}, {'V', 5},
    {'G', 6}, {'B', 7}, {'H', 8}, {'N', 9}, {'J', 10}, {'M', 11},
    {'Q', 12}, {'2', 13}, {'W', 14}, {'3', 15}, {'E', 16}, {'R', 17},
    {'5', 18}, {'T', 19}, {'6', 20}, {'Y', 21}, {'7', 22}, {'U', 23}
}};

struct App {
    pulse::Link link;
    pulse::Estimate estimate;
    pulse::Beat last;
    std::atomic<bool> follow{false};
    std::atomic<int> advance{0};
    bool receiving=false;
    std::string linkText="Independent transport";

    HWND hwnd = nullptr;
    deep303::Deep303Engine engine;
    deep303::WaveOutDriver driver;
    deep303::MidiDeviceManager midi;
    deep303::TapTempo tapTempo;
    deep303::EditHistory history;
    deep303::Pattern pattern;
    std::array<double, deep303::gui::kKnobCount> knobs{};
    std::array<bool, kKeyMap.size()> keyDown{};
    int dragKnob = -1;
    int dragStartY = 0;
    double dragStartValue = 0.0;
    bool playing = false;
    bool square = false;
    std::size_t bank = 0;
    double bpm = 120.0;
    double swing = 0.0;
    int midiIndex = -1;
    deep303::EngineMeters meters{};
    bool audioReady=false;
    std::string status;
};

// ---------------------------------------------------------------------------
// Drawing helpers (GDI)
// ---------------------------------------------------------------------------

const char* buttonLabel(const App& app, const ButtonSpec& b) {
    switch (b.id) {
    case Btn::Play:
        return app.playing ? "STOP" : "PLAY";
    case Btn::Wave:
        return app.square ? "SQUARE" : "SAW";
    case Btn::MidiIn:
        return app.midiIndex < 0 ? "MIDI OFF" : "MIDI ON";
    default:
        return b.label;
    }
}

bool buttonActive(const App& app, Btn id) {
    switch (id) {
    case Btn::Play:
        return app.playing;
    case Btn::Wave:
        return app.square;
    case Btn::MidiIn:
        return app.midiIndex >= 0;
    case Btn::Bank0:
        return app.bank == 0;
    case Btn::Bank1:
        return app.bank == 1;
    case Btn::Bank2:
        return app.bank == 2;
    case Btn::Bank3:
        return app.bank == 3;
    default:
        return false;
    }
}

using Color=unsigned;
#ifndef PREVIEW
struct Surface {
    HDC dc;
    void box(int x,int y,int w,int h,Color c,int radius=0){
        auto brush=SelectObject(dc,GetStockObject(DC_BRUSH));
        auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
        SetDCBrushColor(dc,RGB(c>>16,(c>>8)&255,c&255));
        if(radius)RoundRect(dc,x,y,x+w+1,y+h+1,radius*2,radius*2);
        else Rectangle(dc,x,y,x+w+1,y+h+1);
        SelectObject(dc,pen);SelectObject(dc,brush);
    }
    void txt(int x,int y,int w,int h,std::string s,int size,Color c,bool left=false){
        static struct Fonts {
            HFONT f[32]{};
            ~Fonts(){ for(auto a:f)if(a)DeleteObject(a); }
        } fonts;
        auto& font=fonts.f[size];
        if(!font) font=CreateFontA(-size,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,"Segoe UI");
        auto old=SelectObject(dc,font);
        SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(c>>16,(c>>8)&255,c&255));
        RECT r{x,y,x+w,y+h};
        DrawTextA(dc,s.c_str(),-1,&r,DT_SINGLELINE|DT_NOPREFIX|DT_VCENTER|DT_END_ELLIPSIS|(left?DT_LEFT:DT_CENTER));
        SelectObject(dc,old);
    }
};
#endif
void renderPanel(const App& a,Surface d){
    constexpr Color ink=0x1c2026, paper=0xeae6d9, white=0xfffdf4, orange=0xff702b,
        mint=0x56df93, gold=0xffbf40, muted=0xb3bac3, well=0x111419;
    auto num=[](double v){return std::to_string(int(std::round(v)));};
    d.box(0,0,kWidth,kHeight,paper);
    d.box(0,0,kWidth,72,ink);
    d.box(0,69,kWidth,3,orange);
    d.txt(18,5,175,34,"DEEP-303",25,orange,true);
    d.txt(20,37,170,19,"ACID BASSLINE   /   1.0",12,muted,true);
    d.box(332,14,86,40,well,4);
    d.txt(332,14,86,40,num(a.bpm)+" BPM",16,0xff7659);
    d.box(565,14,92,40,well,4);
    d.txt(565,14,92,40,"SW  "+num(a.swing*100)+"%",15,gold);
    for(int i=0;i<2;i++){
        d.txt(945,14+20*i,20,18,i?"R":"L",12,muted);
        float peak=i?a.meters.peakRight:a.meters.peakLeft;
        for(int j=0;j<17;j++)d.box(968+j*8,18+i*20,6,11,peak>std::pow(10.,(j-16)*.085)?(j>14?orange:j>11?gold:mint):0x393f46,1);
    }
    d.box(16,84,152,32,ink,4);
    d.txt(16,84,152,32,"OSCILLATOR",12,white);
    d.box(285,84,268,32,0xd2cec1,4);
    d.txt(285,84,268,32,deep303::builtInPresetName(a.bank),14,ink);
    for(auto b:kButtons){
        bool active=buttonActive(a,b.id);
        Color bg=active?orange:0x383d45,fg=active?well:white;
        if(b.id==Btn::Play){bg=a.playing?mint:orange;fg=well;}
        if(b.id==Btn::Export)bg=0x275947;
        if(b.id==Btn::Clear)bg=0x694339;
        d.box(b.x,b.y+2,b.w,b.h,well,4);
        d.box(b.x,b.y,b.w,b.h,bg,4);
        d.txt(b.x,b.y,b.w,b.h,buttonLabel(a,b),b.h==40?15:13,fg);
    }
    d.box(16,131,1088,160,0xd6d2c5,7);
    for(int i=0;i<9;i++){
        int x=kKnobFirstX+i*kKnobSpacing,y=kKnobCenterY;
        if(i==1||i==6||i==7)d.box(x-60,145,1,131,0xb3af9f);
        d.txt(x-57,139,114,22,kKnobSpecs[i].label,13,ink);
        double v=a.knobs[i];
        for(int j=0;j<=28;j++){
            double t=(-135+270.*j/28)*kDegToRad;
            d.box(x+int(std::round(42*sin(t)))-2,y-int(std::round(42*cos(t)))-2,4,4,j<=v*28?0xe45417:0x938f86,2);
        }
        auto disc=[&](int r,int offset,Color c){d.box(x-r,y-r+offset,2*r,2*r,c,r);};
        disc(34,3,0xa8a69c); disc(34,0,well); disc(31,-1,0x555961); disc(30,0,0x34383f); disc(25,0,0x292d32);
        double t=(-135+270*v)*kDegToRad;
        for(int j=12;j<31;j++)d.box(x+int(std::round(j*sin(t)))-2,y-int(std::round(j*cos(t)))-2,4,4,white,2);
        d.txt(x-48,251,96,27,num(v*100)+"%",15,ink);
    }
    d.txt(18,296,230,34,"STEP SEQUENCER",15,ink,true);
    d.txt(245,296,858,34,"Click a row to edit    |    Wheel   Octave    |    Shift + click   Pitch    |    Right-click   Accent    |    Ctrl + click   Slide",13,0x474842);
    d.box(16,330,1088,192,ink,6);
    const char* rows[]={"NOTE","GATE","ACCENT","SLIDE"};
    for(int r=0;r<4;r++)d.txt(28,365+30*r,66,28,rows[r],12,muted,true);
    constexpr Color bands[]={0xff694a,0xff9137,0xffc949,0xede8d9};
    for(int i=0;i<16;i++){
        int x=kGridLeft+i*kCellWidth,w=kCellWidth-5;
        auto& s=a.pattern.step(i);
        bool rest=s.gate==deep303::GateMode::Rest, tie=s.gate==deep303::GateMode::Tie;
        bool live=a.playing&&a.engine.currentStep()==size_t(i);
        Color color=bands[i/4];
        d.box(x,340,w,20,live?mint:color,3);
        d.txt(x,340,w,20,(i<9?"0":"")+num(i+1),13,ink);
        if(live)d.box(x-2,363,w+4,122,mint,3);
        for(int j=0;j<4;j++)d.box(x,365+30*j,w,28,j==0?well:0x333840,2);
        d.txt(x,365,w,28,std::string(kNoteNames[int(s.note)])+num(s.midiNote()/12-1),17,rest?0x89909a:white);
        d.box(x,395,w,28,rest?0x333840:tie?gold:color,2);
        d.txt(x,395,w,28,rest?"REST":tie?"TIE":"GATE",12,rest?muted:well);
        d.box(x+14,435,w-28,8,s.accent?orange:ink,3);
        d.box(x+14,465,w-28,8,s.slide?0x6eddec:ink,3);
        d.box(x,493,w,5,live?mint:0x454952,2);
    }
    d.txt(28,486,68,20,"PLAY",11,mint,true);
    d.box(0,536,kWidth,kHeight-536,ink);
    d.box(16,578,1088,1,0x434950);
    d.box(16,586,180,32,a.follow?mint:0x404750,4);
    d.txt(16,586,180,32,a.follow?"LINK 909    ON":"LINK 909    OFF",14,a.follow?ink:white);
    d.txt(211,586,320,32,a.linkText,14,a.follow?gold:muted,true);
    d.txt(532,586,265,32,"303 timing   /   1 ms per click",13,muted);
    d.box(800,586,88,32,0x404750,4);
    d.txt(800,586,88,32,"LATER",13,white);
    d.txt(888,586,112,32,a.advance==0?"0 ms":num(std::abs(a.advance.load()))+(a.advance>0?" ms early":" ms late"),14,gold);
    d.box(1000,586,104,32,0x404750,4);
    d.txt(1000,586,104,32,"EARLIER",13,white);
    d.box(19,554,9,9,a.audioReady?mint:orange,5);
    d.txt(37,536,330,44,a.status,13,white,true);
    auto hz=a.driver.measured();
    std::string mode=a.driver.wasapi()?"WASAPI":"WinMM";
    d.txt(365,536,215,44,!a.driver.isRunning()?"AUDIO OFF":mode+(hz?"   /   "+num(hz)+" Hz":"   /   Checking..."),13,hz&&std::abs(hz-44100)>500?orange:mint);
    d.txt(585,536,520,44,"Space   Play / stop    |    Z-M  /  Q-U   Audition    |    Ctrl + Z   Undo",13,white);
}
#ifndef PREVIEW
void drawFaceplate(const App& a,HDC dc){renderPanel(a,Surface{dc});}
#endif
void paintWindow(const App& app, HDC target) {
    HDC mem = CreateCompatibleDC(target);
    HBITMAP bitmap = CreateCompatibleBitmap(target, kWidth, kHeight);
    HGDIOBJ oldBitmap = SelectObject(mem, bitmap);
    drawFaceplate(app, mem);
    BitBlt(target, 0, 0, kWidth, kHeight, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(mem);
}

// ---------------------------------------------------------------------------
// Engine wiring
// ---------------------------------------------------------------------------

void requestRedraw(const App& app) {
    if (app.hwnd != nullptr) {
        InvalidateRect(app.hwnd, nullptr, FALSE);
    }
}

void applyPattern(App& app) {
    using namespace deep303;
    EngineCommand cmd{EngineCommandType::SetLength};
    cmd.count = app.pattern.length();
    app.engine.postCommand(cmd);
    cmd.type = EngineCommandType::SetStep;
    for (auto& s : app.pattern.steps()) {
        cmd.step = {static_cast<uint8_t>(s.note),s.octave,static_cast<int8_t>(s.octaveOffset),
                    static_cast<EngineGate>(s.gate),s.accent,s.slide,0.0};
        if (!app.engine.postCommand(cmd)) { app.status="Audio queue full"; break; }
        ++cmd.index;
    }
}

void applyTransport(App& app) {
    using namespace deep303;
    if (app.engine.snapshot().playing != app.playing)
        app.engine.postCommand({app.playing ? EngineCommandType::Play : EngineCommandType::Stop});
    app.engine.postCommand({EngineCommandType::SetParam, EngineParam::Bpm, app.bpm});
    app.engine.postCommand({EngineCommandType::SetParam, EngineParam::Swing, app.swing});
}

void applyKnob(App& app, std::size_t index) {
    app.engine.postCommand({deep303::EngineCommandType::SetParam, kKnobSpecs[index].param, app.knobs[index]});
}

void applyWaveform(App& app) {
    app.engine.postCommand({deep303::EngineCommandType::SetParam, deep303::EngineParam::Waveform, app.square ? 1.0 : 0.0});
}

void applyAll(App& app) {
    for (std::size_t i = 0; i < kKnobSpecs.size(); ++i) {
        applyKnob(app, i);
    }
    applyWaveform(app);
    applyTransport(app);
    applyPattern(app);
}

void renderCallback(void* context, float* interleaved, std::size_t frames) noexcept {
    App* app = static_cast<App*>(context);
    const double t=app->estimate.stamp(pulse::now()+app->driver.queuedSeconds(),int(frames));
    if(app->follow){
        pulse::Beat b;
        if(app->link.get(b))app->last=b;
        auto v=app->last;
        if(!v.fresh(pulse::now()))v={};
        app->engine.syncAudio(true,v.run,v.at(t+app->advance.load()*.001),v.bpm,v.swing);
    }else app->engine.syncAudio(false,0,0,124,0);
    constexpr auto n = deep303::WaveOutDriver::kFramesPerBuffer;
    float l[n],r[n];
    while (frames) {
        auto count=std::min(frames,n);
        app->engine.renderBlock(l,r,count);
        for (size_t i=0;i<count;++i) { *interleaved++=l[i]; *interleaved++=r[i]; }
        frames-=count;
    }
}

void setBpm(App& app, double value) {
    app.bpm = std::clamp(value, kMinBpm, kMaxBpm);
    applyTransport(app);
}

void setSwing(App& app, double value) {
    app.swing = std::clamp(value, kMinSwing, kMaxSwing);
    applyTransport(app);
}

void beginEdit(App& app) {
    app.history.recordEdit(app.pattern);
}

void commitEdit(App& app) {
    applyPattern(app);
    requestRedraw(app);
}

void loadBank(App& app, std::size_t index) {
    app.bank = index;
    app.pattern = deep303::builtInPreset(index).value_or(deep303::Pattern{});
    app.history = deep303::EditHistory();
    applyPattern(app);
    requestRedraw(app);
}

void randomizePattern(App& app) {
    static constexpr std::array<deep303::NoteName, 6> kScale = {
        deep303::NoteName::C, deep303::NoteName::DSharp, deep303::NoteName::F,
        deep303::NoteName::FSharp, deep303::NoteName::G, deep303::NoteName::ASharp};
    const std::uint64_t seed = static_cast<std::uint64_t>(GetTickCount64()) * 0x9E3779B97F4A7C15ULL;
    deep303::SplitMix64 rng(seed);
    beginEdit(app);
    for (deep303::Step& s : app.pattern.steps()) {
        s.note = kScale[rng.nextBelow(static_cast<std::uint32_t>(kScale.size()))];
        s.octave = static_cast<std::uint8_t>(2u + rng.nextBelow(2u));
        const double roll = rng.nextUnit();
        if (roll < 0.15) {
            s.gate = deep303::GateMode::Rest;
        } else if (roll < 0.30) {
            s.gate = deep303::GateMode::Tie;
        } else {
            s.gate = deep303::GateMode::Gate;
        }
        s.accent = rng.nextUnit() < 0.30;
        s.slide = rng.nextUnit() < 0.20;
        s.octaveOffset = deep303::OctaveOffset::Normal;
    }
    commitEdit(app);
}

void clearPattern(App& app) {
    beginEdit(app);
    for (deep303::Step& s : app.pattern.steps()) {
        s.gate = deep303::GateMode::Rest;
        s.accent = false;
        s.slide = false;
        s.octaveOffset = deep303::OctaveOffset::Normal;
    }
    commitEdit(app);
}

void undoEdit(App& app) {
    if (app.history.undo(app.pattern)) {
        commitEdit(app);
    }
}

void cycleGate(App& app, std::size_t col) {
    beginEdit(app);
    deep303::Step& s = app.pattern.steps()[col];
    if (s.gate == deep303::GateMode::Gate) {
        s.gate = deep303::GateMode::Tie;
    } else if (s.gate == deep303::GateMode::Tie) {
        s.gate = deep303::GateMode::Rest;
    } else {
        s.gate = deep303::GateMode::Gate;
    }
    commitEdit(app);
}

void toggleAccent(App& app, std::size_t col) {
    beginEdit(app);
    app.pattern.steps()[col].accent = !app.pattern.steps()[col].accent;
    commitEdit(app);
}

void toggleSlide(App& app, std::size_t col) {
    beginEdit(app);
    app.pattern.steps()[col].slide = !app.pattern.steps()[col].slide;
    commitEdit(app);
}

void cycleNote(App& app, std::size_t col) {
    beginEdit(app);
    deep303::Step& s = app.pattern.steps()[col];
    s.note = static_cast<deep303::NoteName>((static_cast<int>(s.note) + 1) % 12);
    if (!s.isValid()) s.octaveOffset=deep303::OctaveOffset::Normal;
    commitEdit(app);
}

void shiftOctave(App& app, std::size_t col, int direction) {
    beginEdit(app);
    deep303::Step& s = app.pattern.steps()[col];
    const int value = std::clamp(static_cast<int>(s.octaveOffset) + direction, -1, 1);
    auto old=s.octaveOffset;
    s.octaveOffset = static_cast<deep303::OctaveOffset>(value);
    if (!s.isValid()) s.octaveOffset=old;
    commitEdit(app);
}

void togglePlay(App& app) {
    app.playing = !app.playing;
    applyTransport(app);
    requestRedraw(app);
}

void tapTempo(App& app) {
    const double now = static_cast<double>(GetTickCount64()) / 1000.0;
    const double bpm = app.tapTempo.tap(now);
    if (bpm > 0.0) {
        setBpm(app, bpm);
    }
    requestRedraw(app);
}

void toggleMidiInput(App& app) {
    const int count = static_cast<int>(app.midi.refresh());
    int next = app.midiIndex + 1;
    if (next >= count) {
        next = -1;
    }
    if (next >= 0) {
        if (app.midi.open(static_cast<std::size_t>(next))) {
            app.midiIndex = next;
            app.status = "MIDI input opened";
        } else {
            app.midi.close();
            app.midiIndex = -1;
            app.status = "MIDI input open failed";
        }
    } else {
        app.midi.close();
        app.midiIndex = -1;
        app.status = "MIDI input off";
    }
    requestRedraw(app);
}

void exportWav(App& app) {
    char path[MAX_PATH];
    std::strcpy(path, "deep303.wav");
    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = app.hwnd;
    ofn.lpstrFilter = "WAV Files (*.wav)\0*.wav\0All Files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = "wav";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (GetSaveFileNameA(&ofn) == 0) {
        return;
    }
    app.driver.stop();
    const bool ok = app.engine.exportWav(std::string(path));
    app.driver.start();
    app.status = ok ? "WAV exported" : "WAV export failed";
    requestRedraw(app);
}

void onButton(App& app, Btn id) {
    if(app.follow && id<=Btn::SwingUp){
        HWND h=FindWindowA("Impact909_Link_v110",nullptr);
        if(h)PostMessageA(h,pulse::remote,static_cast<unsigned>(id),0);
        return;
    }
    switch (id) {
    case Btn::Play:
        togglePlay(app);
        break;
    case Btn::BpmDown:
        setBpm(app, app.bpm - kBpmStep);
        break;
    case Btn::BpmUp:
        setBpm(app, app.bpm + kBpmStep);
        break;
    case Btn::Tap:
        tapTempo(app);
        break;
    case Btn::SwingDown:
        setSwing(app, app.swing - kSwingStep);
        break;
    case Btn::SwingUp:
        setSwing(app, app.swing + kSwingStep);
        break;
    case Btn::Bank0:
    case Btn::Bank1:
    case Btn::Bank2:
    case Btn::Bank3:
        loadBank(app, static_cast<std::size_t>(static_cast<int>(id) - static_cast<int>(Btn::Bank0)) %
                          kBankCount);
        break;
    case Btn::Randomize:
        randomizePattern(app);
        break;
    case Btn::Undo:
        undoEdit(app);
        break;
    case Btn::Clear:
        clearPattern(app);
        break;
    case Btn::Export:
        exportWav(app);
        break;
    case Btn::MidiIn:
        toggleMidiInput(app);
        break;
    case Btn::Wave:
        app.square = !app.square;
        applyWaveform(app);
        requestRedraw(app);
        break;
    }
}

// ---------------------------------------------------------------------------
// Hit testing
// ---------------------------------------------------------------------------

int hitButton(int x, int y) {
    for (std::size_t i = 0; i < kButtons.size(); ++i) {
        const ButtonSpec& b = kButtons[i];
        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int hitKnob(int x, int y) {
    for (std::size_t i = 0; i < kKnobSpecs.size(); ++i) {
        const int cx = kKnobFirstX + static_cast<int>(i) * kKnobSpacing;
        const int dx = x - cx;
        const int dy = y - kKnobCenterY;
        const int reach = kKnobRadius + 4;
        if (dx * dx + dy * dy <= reach * reach) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int gridColumnAt(int x, int y) {
    if (y < kGridTop || y >= kGridTop + kCellHeight) {
        return -1;
    }
    if (x < kGridLeft || x >= kGridLeft + kCellWidth * kGridVisibleColumns) {
        return -1;
    }
    if((x-kGridLeft)%kCellWidth>=kCellWidth-5) return -1;
    return (x - kGridLeft) / kCellWidth;
}

int keyIndexFor(WPARAM vk) {
    for (std::size_t i = 0; i < kKeyMap.size(); ++i) {
        if (static_cast<WPARAM>(kKeyMap[i].vk) == vk) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int lowWord(LPARAM lp) {
    return static_cast<short>(LOWORD(lp));
}

int highWord(LPARAM lp) {
    return static_cast<short>(HIWORD(lp));
}

// ---------------------------------------------------------------------------
// Window procedure
// ---------------------------------------------------------------------------

App* appFromWindow(HWND hwnd) {
    return reinterpret_cast<App*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
}

LRESULT CALLBACK mainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        const CREATESTRUCTA* cs = reinterpret_cast<const CREATESTRUCTA*>(lParam);
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }

    App* app = appFromWindow(hwnd);
    if (app == nullptr) {
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }

    switch (msg) {
    case WM_CREATE: {
        app->hwnd = hwnd;
        app->engine.prepare(deep303::WaveOutDriver::kSampleRate);
        applyAll(*app);
        if (app->driver.open(&renderCallback, app)) {
            app->audioReady=app->driver.start();
            app->status = app->audioReady ? "Audio output ready" : "Audio start failed";
        } else {
            app->status = "Audio output unavailable - UI still active";
        }
        SetTimer(hwnd, kRedrawTimerId, kRedrawIntervalMs, nullptr);
        return 0;
    }

    case WM_TIMER: {
        if(app->follow){
            pulse::Beat b;
            bool valid=app->link.get(b);
            app->playing=valid&&b.run;
            app->linkText=valid?"909 clock   /   "+std::string(app->playing?"Playing":"Ready"):"Waiting for 909 Link 1.1";
            if(valid&&(app->bpm!=b.bpm||app->swing!=b.swing)){
                app->bpm=b.bpm;app->swing=b.swing;
                app->engine.postCommand({deep303::EngineCommandType::SetParam,deep303::EngineParam::Bpm,b.bpm});
                app->engine.postCommand({deep303::EngineCommandType::SetParam,deep303::EngineParam::Swing,b.swing});
            }
        }
        app->meters=app->engine.takeMeters();
        deep303::MidiRawMessage message;
        while (app->midi.popRaw(message)) {
            app->engine.postMidiMessage(message.status,message.data1,message.data2);
        }
        requestRedraw(*app);
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        paintWindow(*app, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_LBUTTONDOWN: {
        const int x = lowWord(lParam);
        const int y = highWord(lParam);
        if(y>=586&&y<618){
            if(x>=16&&x<196){
                app->playing=false;applyTransport(*app);
                app->follow=!app->follow.load();
                app->linkText=app->follow?"Connecting...":"Independent transport";
            }
            if(x>=800&&x<888)app->advance=std::max(-50,app->advance.load()-1);
            if(x>=888&&x<1000)app->advance=0;
            if(x>=1000&&x<1104)app->advance=std::min(50,app->advance.load()+1);
            return 0;
        }
        const int knob = hitKnob(x, y);
        if (knob >= 0) {
            app->dragKnob = knob;
            app->dragStartY = y;
            app->dragStartValue = app->knobs[static_cast<std::size_t>(knob)];
            SetCapture(hwnd);
            return 0;
        }
        const int button = hitButton(x, y);
        if (button >= 0) {
            onButton(*app, kButtons[static_cast<std::size_t>(button)].id);
            return 0;
        }
        const int col = gridColumnAt(x, y);
        if (col >= 0 && static_cast<std::size_t>(col) < app->pattern.steps().size()) {
            const std::size_t c = static_cast<std::size_t>(col);
            if ((wParam & MK_SHIFT) != 0) {
                cycleNote(*app, c);
            } else if ((wParam & MK_CONTROL) != 0) {
                toggleSlide(*app, c);
            } else {
                if(y>=455) toggleSlide(*app,c);
                else if(y>=425) toggleAccent(*app,c);
                else if(y>=365 && y<395) cycleNote(*app,c);
                else cycleGate(*app, c);
            }
        }
        return 0;
    }

    case WM_RBUTTONDOWN: {
        const int col = gridColumnAt(lowWord(lParam), highWord(lParam));
        if (col >= 0 && static_cast<std::size_t>(col) < app->pattern.steps().size()) {
            toggleAccent(*app, static_cast<std::size_t>(col));
        }
        return 0;
    }

    case WM_LBUTTONUP:
        if (app->dragKnob >= 0) {
            app->dragKnob = -1;
            ReleaseCapture();
        }
        return 0;

    case WM_MOUSEMOVE: {
        if (app->dragKnob >= 0 && (wParam & MK_LBUTTON) != 0) {
            const std::size_t i = static_cast<std::size_t>(app->dragKnob);
            const int dy = highWord(lParam) - app->dragStartY;
            const double value = app->dragStartValue -
                                 static_cast<double>(dy) / static_cast<double>(kKnobDragPixels);
            app->knobs[i] = std::clamp(value, 0.0, 1.0);
            applyKnob(*app, i);
            requestRedraw(*app);
        }
        return 0;
    }

    case WM_MOUSEWHEEL: {
        POINT pt{lowWord(lParam), highWord(lParam)};
        ScreenToClient(hwnd, &pt);
        const int col = gridColumnAt(pt.x, pt.y);
        if (col >= 0 && static_cast<std::size_t>(col) < app->pattern.steps().size()) {
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            shiftOctave(*app, static_cast<std::size_t>(col), delta > 0 ? 1 : -1);
        }
        return 0;
    }

    case WM_KEYDOWN: {
        if (wParam == VK_SPACE) {
            if ((lParam & 0x40000000) == 0) {
                onButton(*app, Btn::Play);
            }
            return 0;
        }
        if (wParam == 'Z' && (GetKeyState(VK_CONTROL) & 0x8000) != 0) {
            if ((lParam & 0x40000000) == 0) {
                undoEdit(*app);
            }
            return 0;
        }
        const int idx = keyIndexFor(wParam);
        if (idx >= 0 && (lParam & 0x40000000) == 0) {
            const std::size_t k = static_cast<std::size_t>(idx);
            if (!app->keyDown[k]) {
                app->keyDown[k] = true;
                const int note = kAuditionBaseNote + kKeyMap[k].semitone;
                app->engine.postMidiMessage(0x90,note, kAuditionVelocity);
            }
        }
        return 0;
    }

    case WM_KEYUP: {
        const int idx = keyIndexFor(wParam);
        if (idx >= 0) {
            const std::size_t k = static_cast<std::size_t>(idx);
            if (app->keyDown[k]) {
                app->keyDown[k] = false;
                app->engine.postMidiMessage(0x80,kAuditionBaseNote + kKeyMap[k].semitone,0);
            }
        }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, kRedrawTimerId);
        app->driver.stop();
        app->driver.close();
        app->midi.close();
        app->hwnd = nullptr;
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE /*previousInstance*/, LPSTR /*commandLine*/,
                   int showCommand) {
    auto app = std::make_unique<App>();
    app->pattern = deep303::builtInPreset(0).value_or(deep303::Pattern{});
    for (std::size_t i = 0; i < kKnobSpecs.size(); ++i) {
        app->knobs[i] = kKnobSpecs[i].value;
    }
    app->bpm = 124.0;
    app->swing = 0.0;

    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = mainWndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kWindowClass;
    if (RegisterClassExA(&wc) == 0) {
        return 1;
    }

    RECT frame{0, 0, kWidth, kHeight};
    AdjustWindowRect(&frame, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    HWND hwnd = CreateWindowExA(0, kWindowClass, kWindowTitle,
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                                CW_USEDEFAULT, CW_USEDEFAULT,
                                frame.right - frame.left, frame.bottom - frame.top,
                                nullptr, nullptr, instance, app.get());
    if (hwnd == nullptr) {
        return 1;
    }

    ShowWindow(hwnd, showCommand);
    UpdateWindow(hwnd);

    MSG message{};
    while (GetMessageA(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
    return static_cast<int>(message.wParam);
}
