#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <memory>
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include <random>
#include "drums.h"
#include "app/waveout_driver.h"
#include "app/wav_export.h"
#include "midi/midi_device_manager.h"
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
using namespace drum;
constexpr int W=1136,H=700;
constexpr unsigned ink=0x1b1e24,light=0xebe7da,white=0xfffdf8,orange=0xf46b25,gold=0xffbf37,mint=0x45db7c,gray=0x393d46;
const char* names[]={"Bass Drum","Snare Drum","Low Tom","Mid Tom","High Tom","Rimshot","Handclap","Closed Hi-Hat","Open Hi-Hat","Crash Cymbal","Ride Cymbal"};
const char* ids[]={"BD","SD","LT","MT","HT","RS","CP","CH","OH","CR","RD"};
const char* banks[]={"Classic 909 House","Broken Beat","Rim & Ride","Rolling Toms"};
struct Button{int x,y,w,h;const char*name;};
const Button controls[]={{196,19,90,40,"PLAY"},{300,19,31,40,"-"},{400,19,31,40,"+"},{440,19,54,40,"TAP"},{506,19,31,40,"-"},{598,19,31,40,"+"},{644,19,40,40,"A1"},{689,19,40,40,"A2"},{734,19,40,40,"A3"},{779,19,40,40,"A4"},{833,19,64,40,"FILL"},{906,19,84,40,"RPT OFF"},{17,89,94,32,"RANDOM"},{118,89,68,32,"UNDO"},{193,89,70,32,"CLEAR"},{270,89,127,32,"EXPORT WAV"},{412,89,280,32,"MIDI IN"}};
struct App{
    HWND w{};
    pulse::Link link;
    pulse::Estimate stamp;
    Synth synth;
    State ui;
    Pattern patterns[4]{preset(0),preset(1),preset(2),preset(3)};
    Pattern undo{};
    bool canUndo=false;
    int sel=0,bank=0,drag=-1,device=-1;
    double tapped=0;
    std::string status="Space   Play / stop      |      1-0 and -   Audition      |      Click   Hit      Right-click   Accent";
    deep303::MidiDeviceManager midi;
    deep303::WaveOutDriver driver;
    std::mt19937 rng{unsigned(GetTickCount64())};
    std::atomic<int> cursor{-1},peak{0};
    std::atomic<unsigned> auditions{0};
    std::atomic_flag guard=ATOMIC_FLAG_INIT;
    State mailbox;
    bool changed=false;
    void publish(){
        while(guard.test_and_set())SwitchToThread();
        mailbox=ui;changed=true;guard.clear();
        InvalidateRect(w,nullptr,FALSE);
    }
    void hit(int i){sel=i;auditions.fetch_or(1u<<i);}
    void save(){undo=ui.pat;canUndo=true;}
    void edit(int row,int col,bool accent){
        save();sel=row;
        auto mask=1u<<col;auto& h=ui.pat.hits[row];auto& a=ui.pat.acc[row];
        if(accent){h|=mask;a^=mask;}else{h^=mask;a&=~mask;}
    }
    void exportWav(){
        char path[MAX_PATH]="Impact-909.wav";OPENFILENAMEA dlg{};
        dlg.lStructSize=sizeof(dlg);dlg.hwndOwner=w;dlg.lpstrFilter="WAV (*.wav)\0*.wav\0";dlg.lpstrFile=path;
        dlg.nMaxFile=MAX_PATH;dlg.lpstrDefExt="wav";dlg.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
        if(!GetSaveFileNameA(&dlg))return;
        auto offline=std::make_unique<Synth>();auto a=ui;a.play=true;a.fill=0;
        offline->update(a);offline->phase=0;
        int n=int(std::ceil(44100.*15*64/a.bpm));
        std::vector<float> buf((n+44100)*2);
        offline->render(buf.data(),n);offline->state.play=false;offline->render(buf.data()+2*n,44100);
        std::string err;status=deep303::writeWavFile(path,buf.data(),n+44100,&err)?"909 WAV saved":err;
    }
    void action(int i){
        switch(i){
        case 0:ui.play=!ui.play;break;
        case 1:case 2:ui.bpm=std::clamp(ui.bpm+(i==1?-1:1),20.,300.);break;
        case 3:{double t=pulse::now(),dt=t-tapped;tapped=t;if(dt>=.2&&dt<=3)ui.bpm=std::round(60./dt);break;}
        case 4:case 5:ui.swing=std::clamp(ui.swing+(i==4?-.02:.02),0.,.5);break;
        case 6:case 7:case 8:case 9:patterns[bank]=ui.pat;bank=i-6;ui.pat=patterns[bank];canUndo=false;break;
        case 10:++ui.fill;break;
        case 11:ui.repeat=ui.repeat<0?sel:-1;break;
        case 12:save();ui.pat.hits[sel]=rng()&rng()&65535;ui.pat.acc[sel]=ui.pat.hits[sel]&rng();break;
        case 13:if(canUndo)std::swap(undo,ui.pat);break;
        case 14:save();ui.pat={};break;
        case 15:exportWav();break;
        case 16:{int next=device+1;midi.close();device=-1;
            if(next<int(midi.refresh())&&midi.open(next))device=next;
            break;}
        }
        publish();
    }
    void adjust(int x){
        if(drag==6)ui.volume=std::clamp((x-1003)/114.,0.,1.);
        else if(drag>=0)ui.ch[sel].param[drag]=std::clamp((x-19-drag*185)/172.,0.,1.);
        publish();
    }
    void click(int x,int y,bool right){
        for(int i=0;i<17;i++){
            auto b=controls[i];if(x>=b.x&&x<b.x+b.w&&y>=b.y&&y<b.y+b.h){action(i);return;}
        }
        if(x>=1003&&x<1118&&y>=30&&y<57)drag=6;
        if(x>=19&&x<1121&&y>=265&&y<295&&(x-19)%185<172)drag=(x-19)/185;
        if(drag>=0){SetCapture(w);adjust(x);return;}
        if(x>=18&&x<1118&&y>=136&&y<225){
            int i=(x-18)/100;
            if(y<199)hit(i);
            else if((x-18)%100<48)ui.ch[i].mute=!ui.ch[i].mute;
            else ui.ch[i].solo=!ui.ch[i].solo;
        }
        if(y>=330&&y<517&&x>=72&&x<1128)edit((y-330)/17,(x-72)/66,right);
        if(y>=540&&y<638&&x>=18&&x<1106)edit(sel,(x-18)/68,right);
        publish();
    }
    void draw(Surface d){
        auto num=[](double n){return std::to_string(int(std::round(n)));};
        d.box(0,0,W,H,light);d.box(0,0,W,75,ink);d.box(0,74,W,4,orange);
        d.txt(16,8,177,31,"IMPACT-909",22,orange,true);
        d.txt(17,40,175,22,driver.isRunning()?(link.page?"44.1 kHz   /   MASTER":"LOCAL ONLY"):"AUDIO OFF",12,driver.isRunning()?mint:orange,true);
        for(int i=0;i<17;i++){
            auto b=controls[i];auto c=i==0?(ui.play?mint:orange):i==bank+6?orange:i==15?0x305b4b:i==14?0x654139:i==11&&ui.repeat>=0?gold:gray;
            std::string label=b.name;
            if(i==0&&ui.play)label="STOP";
            if(i==11&&ui.repeat>=0)label=std::string("RPT ")+ids[ui.repeat];
            if(i==16)label=device>=0?"MIDI IN   "+midi.deviceName(device):"MIDI IN   /   OFF   (click to scan)";
            d.box(b.x,b.y,b.w,b.h,c,3);d.txt(b.x,b.y,b.w,b.h,label,13,c==gold||c==mint||c==orange?ink:white);
        }
        d.txt(332,19,67,40,num(ui.bpm)+" BPM",13,orange);d.txt(538,19,59,40,"SW "+num(ui.swing*100)+"%",13,gold);
        d.txt(1003,8,114,20,"MASTER",12,white);d.box(1003,31,114,22,gray);d.box(1003,31,int(114*ui.volume),22,orange);
        d.box(707,89,218,32,ink,3);d.txt(707,89,218,32,"A"+num(bank+1)+"   "+banks[bank],14,gold);
        d.box(937,89,180,32,ink,3);d.txt(938,89,34,32,"VU",12,white);
        for(int i=0;i<17;i++)d.box(972+i*8,97,6,16,i<peak.load()?(i>14?orange:mint):gray);
        for(int i=0;i<11;i++){
            int x=18+i*100;d.box(x,136,94,62,sel==i?orange:0xa7a499,4);d.box(x+2,138,90,58,sel==i?white:0xd7d3c7,3);
            d.txt(x,145,94,24,ids[i],15,ink);d.txt(x,169,94,24,names[i],12,ink);
            for(int j=0;j<2;j++){d.box(x+49*j,202,45,22,(j?ui.ch[i].solo:ui.ch[i].mute)?(j?gold:orange):0xbdbab0,3);d.txt(x+49*j,202,45,22,j?"S":"M",12,ink);}
        }
        d.box(15,234,1106,73,0xd5d1c5,4);
        d.txt(24,234,500,30,std::string("VOICE SYNTHESIS    /    ")+names[sel],13,ink,true);
        auto p=ui.ch[sel].param;char decay[32];std::snprintf(decay,32,"DECAY   %.2fx",std::exp2(4*p[2]-2));
        std::string labels[]={"LEVEL   "+num(p[0]*32-24)+" dB",sel==6?"SPREAD   "+num(p[1]*100)+"%":"TUNE   "+num(p[1]*24-12)+" st",decay,"TONE   "+num(p[3]*100)+"%","DRIVE   "+num(p[4]*100)+"%","PAN   "+num(p[5]*200-100)};
        for(int i=0;i<6;i++){int x=19+185*i;d.box(x,265,172,30,ink,3);d.box(x,290,int(172*p[i]),5,orange);d.txt(x,265,172,25,labels[i],13,white);}
        d.box(15,318,1112,207,ink,5);int pos=cursor.load();
        for(int j=0;j<11;j++){
            int y=330+j*17;d.txt(16,y,54,15,ids[j],12,j==sel?orange:white);
            for(int i=0;i<16;i++){
                int x=72+i*66;
                if(i==pos)d.box(x-1,y-1,64,16,mint);
                d.box(x,y,62,14,(ui.pat.hits[j]>>i)&1?((ui.pat.acc[j]>>i)&1?gold:orange):(i==pos?0x586367:i%4?0x30343b:gray));
            }
        }
        unsigned band[]={0xdc553c,0xf78b32,0xf7be40,0xfffcf0};
        for(int i=0;i<16;i++){
            int x=18+i*68;bool hit=ui.pat.hits[sel]&(1<<i),acc=ui.pat.acc[sel]&(1<<i);
            d.box(x,540,62,98,band[i/4],4);d.box(x+18,551,26,12,i==pos?mint:hit?(acc?0xffea44:0xff3626):0x432b25,2);
            d.txt(x,570,62,26,num(i+1),15,ink);d.txt(x,603,62,26,hit?(acc?"ACC":"ON"):"-",13,ink);
        }
        d.box(0,664,W,36,ink);d.txt(17,664,876,36,status,13,white,true);
        auto hz=driver.measured();
        std::string mode=driver.wasapi()?"WASAPI":"WinMM";
        d.txt(894,664,229,36,!driver.isRunning()?"AUDIO OFF":mode+(hz?"   /   "+num(hz)+" Hz":"   /   Checking..."),13,hz&&std::abs(hz-44100)>500?orange:mint);
    }
};
void render(void* ctx,float* buf,size_t n) noexcept{
    auto& a=*static_cast<App*>(ctx);
    double t=a.stamp.stamp(pulse::now()+a.driver.queuedSeconds(),int(n));
    if(!a.guard.test_and_set()){
        bool update=a.changed;auto copy=a.mailbox;a.changed=false;a.guard.clear();
        if(update)a.synth.update(copy);
    }
    if(a.link.page)a.link.page->send(a.synth.beat(t));
    unsigned mask=a.auditions.exchange(0);
    for(int i=0;i<11;i++)if(mask&(1u<<i))a.synth.hit(i,1.);
    a.synth.render(buf,int(n));a.cursor.store(a.synth.current);
    float peak=0;for(size_t j=0;j<n*2;j++)peak=std::max(peak,std::abs(buf[j]));
    a.peak.store(std::max(a.peak.load()-1,int(peak*18)));
}
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM key,LPARAM l){
    if(m==WM_NCCREATE)SetWindowLongPtrA(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTA*>(l)->lpCreateParams));
    auto a=reinterpret_cast<App*>(GetWindowLongPtrA(h,GWLP_USERDATA));
    if(!a)return DefWindowProcA(h,m,key,l);
    switch(m){
    case WM_CREATE:
        a->w=h;a->publish();a->synth.sequence=GetTickCount64();
        if(!a->driver.open(render,a)||!a->driver.start())a->status="Audio device unavailable";
        SetTimer(h,1,30,nullptr);return 0;
    case WM_TIMER:{
        deep303::MidiRawMessage ev;
        while(a->midi.popRaw(ev))if((ev.status&240)==144&&ev.data2){
            int notes[]={36,38,41,45,50,37,39,42,46,49,51};
            for(int i=0;i<11;i++)if(ev.data1==notes[i])a->hit(i);
        }
        InvalidateRect(h,nullptr,FALSE);return 0;
    }
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);auto mem=CreateCompatibleDC(dc);
        auto bitmap=CreateCompatibleBitmap(dc,W,H);auto old=SelectObject(mem,bitmap);
        a->draw({mem});BitBlt(dc,0,0,W,H,mem,0,0,SRCCOPY);
        SelectObject(mem,old);DeleteObject(bitmap);DeleteDC(mem);EndPaint(h,&ps);return 0;
    }
    case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:a->click(LOWORD(l),HIWORD(l),m==WM_RBUTTONDOWN);return 0;
    case WM_MOUSEMOVE:if(a->drag>=0&&(key&MK_LBUTTON))a->adjust(short(LOWORD(l)));return 0;
    case WM_LBUTTONUP:case WM_CAPTURECHANGED:a->drag=-1;if(GetCapture()==h)ReleaseCapture();return 0;
    case pulse::remote:if(key<=5)a->action(int(key));return 0;
    case WM_KEYDOWN:
        if(l&0x40000000)return 0;
        if(key==VK_SPACE)a->action(0);
        if(key>='1'&&key<='9')a->hit(key-'1');
        if(key=='0')a->hit(9);
        if(key==VK_OEM_MINUS)a->hit(10);
        if(key=='Z'&&(GetKeyState(VK_CONTROL)&0x8000))a->action(13);
        return 0;
    case WM_DESTROY:
        KillTimer(h,1);a->driver.close();a->midi.close();
        if(a->link.page)a->link.page->send({});
        PostQuitMessage(0);return 0;
    }
    return DefWindowProcA(h,m,key,l);
}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE,LPSTR,int show){
    auto lock=CreateMutexW(nullptr,FALSE,L"Local\\ImpactMaster_v110");
    if(!lock||GetLastError()==ERROR_ALREADY_EXISTS){
        MessageBoxA(nullptr,"Start just one IMPACT-909 Link master.","909 Link",MB_OK);return 1;
    }
    auto a=std::make_unique<App>();WNDCLASSA c{};c.lpfnWndProc=proc;c.hInstance=inst;c.lpszClassName="Impact909_Link_v110";
    c.hCursor=LoadCursorA(nullptr,IDC_ARROW);if(!RegisterClassA(&c))return 1;
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT rect{0,0,W,H};AdjustWindowRect(&rect,style,FALSE);
    HWND h=CreateWindowA(c.lpszClassName,"IMPACT-909  |  Rhythm Composer  |  Link Master 1.1",style,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,inst,a.get());
    if(!h)return 1;
    ShowWindow(h,show);MSG msg{};
    while(GetMessageA(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageA(&msg);}
    CloseHandle(lock);return 0;
}
