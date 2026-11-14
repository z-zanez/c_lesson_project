#include "backend.hpp"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/cursorfont.h>
#include <X11/Xft/Xft.h>
#include <clocale>
#include <cmath>
#include <filesystem>
#include <functional>

struct Rect {int x,y,w,h;bool contains(int px,int py)const{return px>=x&&py>=y&&px<x+w&&py<y+h;}};
struct Button {Rect box;string label;function<void()> action;bool enabled=true;};

static string chinese(string value){
    const vector<pair<string,string>> messages={
        {"Gomoku does not allow pass","五子棋不允许虚着"},{"intersection occupied","此处已有棋子，请选择空点"},
        {"no active game","当前没有进行中的对局"},{"invalid action","无效的操作"},
        {"coordinates outside board","落子坐标超出棋盘"},{"type must be go or gomoku","请选择围棋或五子棋"},
        {"board size must be 8..19","棋盘尺寸须为 8 至 19"},{"game active: use restart","对局正在进行，请使用重新开始"},
        {"no game to restart","当前没有可重新开始的对局"},{"nothing to undo","当前没有可撤销的动作"},
        {"undo limit reached (3 per game)","本局已用完 3 次悔棋机会"},{"no game to save","当前没有可保存的对局"},
        {"empty filename","文件名不能为空"},{"cannot create save file","无法创建存档，请检查目录和写入权限"},
        {"save failed","保存失败，请检查磁盘空间和写入权限"},{"cannot open save","无法打开存档，请检查文件路径和读取权限"},
        {"truncated save header","存档头部不完整"},{"unsupported save format","不支持此存档格式或版本"},
        {"invalid save header","存档头部参数无效"},{"truncated action","存档动作记录不完整"},
        {"unknown saved action","存档包含未知动作"},{"invalid non-move coordinates","存档中非落子动作的坐标无效"},
        {"trailing data in save","存档末尾存在多余内容"},{"pipe failed","无法创建规则引擎通信管道"},
        {"fork failed","无法启动规则引擎进程"},{"fdopen failed","无法打开规则引擎通信流"},
        {"engine write failed","向规则引擎发送操作失败"},{"engine disconnected","规则引擎已断开，请检查依赖和运行目录"},
        {"BLACK wins (five or more)","黑方获胜：连成五子或更多"},{"WHITE wins (five or more)","白方获胜：连成五子或更多"},
        {"DRAW: full board","平局：棋盘已满"},{"WHITE wins (BLACK resigned)","白方获胜：黑方认输"},
        {"BLACK wins (WHITE resigned)","黑方获胜：白方认输"}};
    for(const auto& item:messages)if(value==item.first)return item.second;
    if(value.rfind("illegal Go move / engine:",0)==0)return "围棋落子无效：已有棋子、自杀或违反同形禁着规则";
    if(value.rfind("filesystem error:",0)==0)return "无法读取存档目录，请检查目录是否存在及读取权限";
    if(value.rfind("Area score: ",0)==0){
        for(const auto& item:vector<pair<string,string>>{{"Area score: ","面积计分："},{"BLACK","黑方"},{"WHITE","白方"},{" wins by ","胜 "},{"; ","，"}}){
            size_t at=0;while((at=value.find(item.first,at))!=string::npos){value.replace(at,item.first.size(),item.second);at+=item.second.size();}}
        return value+" 点";
    }
    return "操作失败，请检查运行环境和输入文件";
}

// The graphical client reads immutable state and sends operations to GameSession.
class GuiClient {
    GameSession game;
    Display* display=nullptr;Window window{};GC gc{};Pixmap frame{};XftFont* font=nullptr;XftFont* titleFont=nullptr;XftDraw* textLayer=nullptr;
    Atom closeMessage{};int width=1120,height=820;bool running=true,hints=true;
    vector<Button> buttons;string selected="gomoku",feedback="请选择棋种并开始对局。";
    int selectedSize=9;bool error=false;
    string modal,path="saves/gui.save";size_t page=0;vector<string> files;
    int bx=60,by=130,side=600;double step=75;
    unsigned long bg{},ink{},muted{},accent{},line{},paper{},boardColor{},danger{},white{},black{},jade{},grid{},rim{},shadow{};
    unsigned long color(const char* hex){XColor c{};XParseColor(display,DefaultColormap(display,0),hex,&c);XAllocColor(display,DefaultColormap(display,0),&c);return c.pixel;}
    void fill(Rect r,unsigned long c){XSetForeground(display,gc,c);XFillRectangle(display,frame,gc,r.x,r.y,r.w,r.h);}
    int textWidth(const string& s){XGlyphInfo extent{};XftTextExtentsUtf8(display,font,reinterpret_cast<const FcChar8*>(s.data()),int(s.size()),&extent);return extent.xOff;}
    static size_t nextChar(const string& s,size_t at){++at;while(at<s.size()&&(static_cast<unsigned char>(s[at])&0xc0)==0x80)++at;return at;}
    size_t fitting(const string& s,int pixels){size_t end=0;while(end<s.size()){size_t next=nextChar(s,end);if(textWidth(s.substr(0,next))>pixels)break;end=next;}return end;}
    void text(int x,int y,const string& s,unsigned long c,XftFont* face=nullptr){
        string clean=s;for(char& ch:clean)if(static_cast<unsigned char>(ch)<32)ch=' ';
        XColor rgb{};rgb.pixel=c;XQueryColor(display,DefaultColormap(display,0),&rgb);
        XftColor color{c,{rgb.red,rgb.green,rgb.blue,65535}};
        XftDrawStringUtf8(textLayer,&color,face?face:font,x,y,reinterpret_cast<const FcChar8*>(clean.data()),int(clean.size()));
    }
    void rule(int x1,int y1,int x2,int y2,unsigned long c){XSetForeground(display,gc,c);XDrawLine(display,frame,gc,x1,y1,x2,y2);}
    void border(Rect r,unsigned long c){XSetForeground(display,gc,c);XDrawRectangle(display,frame,gc,r.x,r.y,r.w,r.h);}
    void wrapped(int x,int y,string value,int cols,unsigned long c,int maxLines=5){
        for(int n=0;!value.empty()&&n<maxLines;++n){size_t len=fitting(value,cols*9);if(!len)len=nextChar(value,0);
            text(x,y+n*21,value.substr(0,len),c);value.erase(0,len);while(!value.empty()&&value[0]==' ')value.erase(0,1);}
    }
    void button(Rect r,string label,function<void()> action,bool enabled=true,bool active=false){
        bool selected=active&&enabled;
        fill(r,selected?accent:(enabled?paper:bg));border(r,selected?accent:line);
        if(selected)border({r.x+3,r.y+3,r.w-6,r.h-6},paper);
        string shown=textWidth(label)>r.w-24?label.substr(0,fitting(label,r.w-24-textWidth("...")))+"...":label;
        int tx=r.w>400?r.x+12:r.x+(r.w-textWidth(shown))/2;
        text(tx,r.y+r.h/2+5,shown,enabled?(selected?white:ink):muted);
        buttons.push_back({r,move(label),move(action),enabled});
    }
    void execute(const string& label,const function<void()>& operation){
        try{operation();feedback=label;error=false;}catch(const exception& e){feedback=chinese(e.what());error=true;}
    }
    void listFiles(){files.clear();page=0;for(const auto& p:filesystem::directory_iterator("saves")){
        if(p.is_regular_file()&&p.path().extension()==".save")files.push_back(p.path().string());}sort(files.begin(),files.end());}
    void openFile(const string& mode){modal=mode;execute("请选择存档或输入文件路径。",[&]{listFiles();});}
    void fileAction(){
        bool ok=false;execute(modal=="save"?"已保存对局："+path:"已读取对局："+path,[&]{
            if(modal=="save")game.save(path);else game.load(path);ok=true;});
        if(ok)modal.clear();
    }
    void stone(int x,int y,int c,int radius){
        XSetForeground(display,gc,shadow);XFillArc(display,frame,gc,x-radius+2,y-radius+3,2*radius,2*radius,0,360*64);
        XSetForeground(display,gc,c==1?black:white);XFillArc(display,frame,gc,x-radius,y-radius,2*radius,2*radius,0,360*64);
        XSetForeground(display,gc,c==1?ink:muted);XDrawArc(display,frame,gc,x-radius,y-radius,2*radius,2*radius,0,360*64);
        XSetForeground(display,gc,c==1?muted:paper);XDrawArc(display,frame,gc,x-radius+3,y-radius+3,2*radius-6,2*radius-6,45*64,90*64);
    }
    void drawBoard(){
        int n=game.exists()?game.state().size:selectedSize;
        side=min(width-400,height-270);bx=50+(width-350-100-side)/2;by=125;step=double(side)/(n-1);
        fill({bx-21,by-20,side+48,side+48},shadow);
        fill({bx-24,by-24,side+48,side+48},boardColor);
        border({bx-24,by-24,side+48,side+48},rim);
        border({bx-19,by-19,side+38,side+38},rim);
        for(int i=0;i<n;++i){int p=int(i*step);rule(bx+p,by,bx+p,by+side,grid);rule(bx,by+p,bx+side,by+p,grid);
            text(bx+p-5,by+side+45,to_string(i+1),muted);text(bx-43,by+side-p+5,to_string(i+1),muted);}
        // Familiar star points are visual landmarks, independent of game rules.
        if(n==9||n==13||n==19){
            int low=n==9?2:3,high=n-1-low,mid=n/2;
            vector<pair<int,int>> stars{{low,low},{low,high},{high,low},{high,high},{mid,mid}};
            if(n==19)for(auto p:vector<pair<int,int>>{{low,mid},{high,mid},{mid,low},{mid,high}})stars.push_back(p);
            XSetForeground(display,gc,grid);
            for(auto p:stars){int sx=bx+int(p.first*step),sy=by+int(p.second*step);XFillArc(display,frame,gc,sx-3,sy-3,6,6,0,360*64);}
        }
        if(game.exists())for(int y=1;y<=n;++y)for(int x=1;x<=n;++x){int c=game.state().cells[(y-1)*n+x-1];
            if(c)stone(bx+int((x-1)*step),by+side-int((y-1)*step),c,max(7,int(step*.40)));}
    }
    void drawModal(){
        buttons.clear();int x=(width-620)/2,y=(height-480)/2;
        fill({x-8,y-8,636,496},jade);fill({x,y,620,480},paper);
        rule(x+25,y+47,x+595,y+47,line);fill({x+25,y+46,42,3},accent);
        if(modal=="restart"||modal=="resign"){
            text(x+25,y+40,modal=="restart"?"确认重新开始当前对局？":"确认认输？",ink);
            wrapped(x+25,y+85,modal=="restart"?"当前棋盘将清空，悔棋次数将重置。":"当前行棋方认输，对局将立即结束。",57,muted);
            button({x+25,y+170,160,42},"确认",[&]{string action=modal;modal.clear();execute(action=="restart"?"已重新开始对局。":"当前行棋方已认输。",[&]{if(action=="restart")game.restart();else game.act({"resign"});});});
            button({x+205,y+170,160,42},"取消",[&]{modal.clear();});return;
        }
        text(x+25,y+35,modal=="save"?"保存对局":"读取对局",ink);
        text(x+25,y+68,"文件路径",muted);
        fill({x+25,y+82,570,38},bg);border({x+25,y+82,570,38},accent);
        string visible=path;bool shortened=false;while(textWidth(visible+"_")>520){visible.erase(0,nextChar(visible,0));shortened=true;}if(shortened)visible="..."+visible;text(x+34,y+107,visible+"_",ink);
        for(size_t k=page;k<min(files.size(),page+6);++k){string file=files[k];button({x+25,y+135+int(k-page)*32,570,28},file,[this,file]{path=file;});}
        button({x+25,y+338,90,32},"上一页",[&]{page=page>=6?page-6:0;},page>0);
        button({x+125,y+338,90,32},"下一页",[&]{page+=6;},page+6<files.size());
        wrapped(x+25,y+395,error?feedback:(modal=="save"?"保存将覆盖同一路径的已有文件。":"读取成功后将替换当前对局。"),62,error?danger:muted,2);
        button({x+330,y+425,125,36},modal=="save"?"保存":"读取",[&]{fileAction();});
        button({x+470,y+425,125,36},"取消",[&]{modal.clear();});
    }
    void draw(){
        if(textLayer)XftDrawDestroy(textLayer);
        if(frame)XFreePixmap(display,frame);
        frame=XCreatePixmap(display,window,width,height,DefaultDepth(display,0));buttons.clear();fill({0,0,width,height},bg);
        textLayer=XftDrawCreate(display,frame,DefaultVisual(display,0),DefaultColormap(display,0));
        fill({35,23,42,46},accent);border({38,26,36,40},paper);
        text(40,56,"弈",white,titleFont);
        text(94,48,"棋类对战平台",ink,titleFont);text(96,72,"五子棋 / 围棋",jade);
        rule(30,85,width-30,85,line);fill({30,84,47,3},accent);
        drawBoard();int x=width-305,y=115;
        text(x,y,"新对局",jade);rule(x+66,y-6,x+260,y-6,line);
        button({x,y+17,125,38},"五子棋",[&]{selected="gomoku";},true,selected=="gomoku");
        button({x+135,y+17,125,38},"围棋",[&]{selected="go";},true,selected=="go");
        text(x,y+85,"棋盘尺寸",muted);
        button({x,y+101,50,36},"-",[&]{--selectedSize;},selectedSize>8);
        text(x+78,y+125,to_string(selectedSize)+" x "+to_string(selectedSize),ink);
        button({x+210,y+101,50,36},"+",[&]{++selectedSize;},selectedSize<19);
        bool active=game.exists()&&!game.state().ended;
        button({x,y+151,260,40},"开始对局",[&]{execute("新对局已开始。",[&]{game.start(selected,selectedSize);});},!active,true);
        rule(x,y+212,x+260,y+212,line);
        string state=game.exists()?(game.state().ended?"对局已结束":game.state().turn==1?"轮到黑方":"轮到白方"):"准备就绪";
        text(x,y+242,state,jade);
        if(game.exists()){
            text(x,y+269,string(game.type()=="go"?"围棋":"五子棋")+" | "+to_string(game.state().size)+" x "+to_string(game.state().size),ink);
            text(x,y+294,"动作 "+to_string(game.moves())+" | 已悔棋 "+to_string(game.undos())+"/3",muted);
            if(!game.state().ended)stone(x+240,y+238,game.state().turn,12);
        }
        button({x,y+315,125,38},"悔棋",[&]{execute("已撤销上一步动作。",[&]{game.undo();});},game.exists()&&game.moves()>0&&game.undos()<3);
        button({x+135,y+315,125,38},"虚着",[&]{execute("当前行棋方已虚着。",[&]{game.act({"pass"});});},active&&game.type()=="go");
        button({x,y+363,125,38},"重新开始",[&]{modal="restart";},game.exists());
        button({x+135,y+363,125,38},"认输",[&]{modal="resign";},active);
        button({x,y+411,125,38},"保存",[&]{openFile("save");},game.exists());
        button({x+135,y+411,125,38},"读取",[&]{openFile("load");});
        button({x,y+459,260,36},hints?"[x] 操作提示":"[ ] 操作提示",[&]{hints=!hints;});
        if(hints)wrapped(x,y+523,"黑方先行，双方轮流落子。围棋死子提净后连续虚着两次结束，白方贴 7.5 点。",29,muted,5);
        int fy=height-60;
        if(game.exists()&&game.state().ended)wrapped(35,fy-15,chinese(game.state().result),(width-80)/9,jade,1);
        wrapped(35,fy+14,feedback,(width-80)/9,error?danger:ink,2);
        if(!modal.empty())drawModal();
        XCopyArea(display,frame,window,gc,0,0,width,height,0,0);XFlush(display);
    }
    void click(int x,int y){
        for(auto& b:buttons)if(b.box.contains(x,y)){if(b.enabled){auto action=b.action;action();}return;}
        if(!modal.empty())return;
        if(!game.exists()||game.state().ended)return;
        int gx=int(lround((x-bx)/step))+1,gy=int(lround((by+side-y)/step))+1;
        int n=game.state().size;
        if(gx<1||gy<1||gx>n||gy>n||abs(x-(bx+(gx-1)*step))>step*.42||abs(y-(by+side-(gy-1)*step))>step*.42)return;
        execute("已落子于 ("+to_string(gx)+", "+to_string(gy)+")。",[&]{game.act({"play",gx,gy});});
    }
public:
    GuiClient(){
        setlocale(LC_ALL,"");
        display=XOpenDisplay(nullptr);require(display,"无法连接显示服务，请使用 ssh -X A100 或图形桌面运行。");
        window=XCreateSimpleWindow(display,DefaultRootWindow(display),0,0,width,height,0,0,0);
        Xutf8SetWMProperties(display,window,"棋类对战平台","棋类对战平台",nullptr,0,nullptr,nullptr,nullptr);
        const string title="棋类对战平台";
        XChangeProperty(display,window,XInternAtom(display,"_NET_WM_NAME",False),XInternAtom(display,"UTF8_STRING",False),8,PropModeReplace,reinterpret_cast<const unsigned char*>(title.data()),int(title.size()));
        XSizeHints size{};size.flags=PMinSize;size.min_width=1000;size.min_height=800;XSetWMNormalHints(display,window,&size);
        XSelectInput(display,window,ExposureMask|ButtonPressMask|KeyPressMask|StructureNotifyMask);
        closeMessage=XInternAtom(display,"WM_DELETE_WINDOW",False);XSetWMProtocols(display,window,&closeMessage,1);
        Cursor cursor=XCreateFontCursor(display,XC_left_ptr);XDefineCursor(display,window,cursor);XFreeCursor(display,cursor);
        gc=XCreateGC(display,window,0,nullptr);
        require(filesystem::exists("vendor/fonts/wqy-microhei.ttc"),"缺少中文字体，请先运行依赖准备脚本。");
        require(FcConfigAppFontAddFile(nullptr,reinterpret_cast<const FcChar8*>("vendor/fonts/wqy-microhei.ttc")),"无法注册中文字体。");
        font=XftFontOpenName(display,0,"WenQuanYi Micro Hei:pixelsize=17");
        require(font,"无法加载中文字体。");
        require(XftCharExists(display,font,0x68cb),"当前字体缺少中文字符。");
        require(FcConfigAppFontAddFile(nullptr,reinterpret_cast<const FcChar8*>("vendor/fonts/ukai.ttc")),"无法加载楷体标题字体，请先运行依赖准备脚本。");
        titleFont=XftFontOpenName(display,0,"AR PL UKai CN:pixelsize=32");
        require(titleFont&&XftCharExists(display,titleFont,0x5f08),"无法加载楷体标题字体。");
        bg=color("#f2f5f4");paper=color("#ffffff");boardColor=color("#dfc495");ink=color("#293534");muted=color("#65716d");accent=color("#9b3d35");line=color("#bac5c0");danger=color("#a32c30");white=color("#fafbf9");black=color("#202725");
        jade=color("#43665e");grid=color("#8b7859");rim=color("#b49b70");shadow=color("#bac0b7");
        XMapWindow(display,window);
    }
    ~GuiClient(){if(display){if(textLayer)XftDrawDestroy(textLayer);if(frame)XFreePixmap(display,frame);if(titleFont)XftFontClose(display,titleFont);if(font)XftFontClose(display,font);XFreeGC(display,gc);XDestroyWindow(display,window);XCloseDisplay(display);}}
    void run(){while(running){XEvent e;XNextEvent(display,&e);
        if(e.type==ClientMessage&&Atom(e.xclient.data.l[0])==closeMessage)running=false;
        else if(e.type==ConfigureNotify){width=max(1000,e.xconfigure.width);height=max(800,e.xconfigure.height);}
        else if(e.type==ButtonPress&&e.xbutton.button==Button1)click(e.xbutton.x,e.xbutton.y);
        else if(e.type==KeyPress&&!modal.empty()){
            char s[64];KeySym key;int n=XLookupString(&e.xkey,s,sizeof(s),&key,nullptr);
            if(key==XK_Escape)modal.clear();
            else if(modal=="save"||modal=="load"){
                if(key==XK_BackSpace){if(!path.empty()){size_t at=path.size()-1;while(at>0&&(static_cast<unsigned char>(path[at])&0xc0)==0x80)--at;path.erase(at);}}
                else if((e.xkey.state&ControlMask)&&(key==XK_a||key==XK_A))path.clear();
                else if(key==XK_Return)fileAction();
                else if(n>0&&path.size()+n<512)for(int i=0;i<n;++i)if(s[i]>=32&&s[i]<127)path+=s[i];
            }
        }
        if(running)draw();
    }}
};
int main(){signal(SIGPIPE,SIG_IGN);try{GuiClient().run();}catch(const exception& e){string message=e.what();bool translated=any_of(message.begin(),message.end(),[](unsigned char c){return c>=128;});cerr<<"启动失败："<<(translated?message:chinese(message))<<'\n';return 1;}}
