#include "backend.hpp"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/cursorfont.h>
#include <cmath>
#include <filesystem>
#include <functional>

struct Rect {int x,y,w,h;bool contains(int px,int py)const{return px>=x&&py>=y&&px<x+w&&py<y+h;}};
struct Button {Rect box;string label;function<void()> action;bool enabled=true;};

// The graphical client reads immutable state and sends operations to GameSession.
class GuiClient {
    GameSession game;
    Display* display=nullptr;Window window{};GC gc{};Pixmap frame{};XFontStruct* font=nullptr;
    Atom closeMessage{};int width=1120,height=820;bool running=true,hints=true;
    vector<Button> buttons;string selected="gomoku",feedback="Choose a game and start a match.";
    int selectedSize=9;bool error=false;
    string modal,path="saves/gui.save";size_t page=0;vector<string> files;
    int bx=60,by=130,side=600;double step=75;
    unsigned long bg{},ink{},muted{},accent{},line{},paper{},boardColor{},danger{},white{},black{};
    unsigned long color(const char* hex){XColor c{};XParseColor(display,DefaultColormap(display,0),hex,&c);XAllocColor(display,DefaultColormap(display,0),&c);return c.pixel;}
    void fill(Rect r,unsigned long c){XSetForeground(display,gc,c);XFillRectangle(display,frame,gc,r.x,r.y,r.w,r.h);}
    void text(int x,int y,const string& s,unsigned long c){string clean=s;for(char& ch:clean)if(static_cast<unsigned char>(ch)<32)ch=' ';XSetForeground(display,gc,c);XDrawString(display,frame,gc,x,y,clean.c_str(),int(clean.size()));}
    void rule(int x1,int y1,int x2,int y2,unsigned long c){XSetForeground(display,gc,c);XDrawLine(display,frame,gc,x1,y1,x2,y2);}
    void border(Rect r,unsigned long c){XSetForeground(display,gc,c);XDrawRectangle(display,frame,gc,r.x,r.y,r.w,r.h);}
    void wrapped(int x,int y,string value,int cols,unsigned long c,int maxLines=5){
        for(int n=0;!value.empty()&&n<maxLines;++n){size_t len=min(value.size(),size_t(cols));
            if(len<value.size()){auto space=value.rfind(' ',len);if(space!=string::npos&&space>0)len=space;}
            text(x,y+n*21,value.substr(0,len),c);value.erase(0,len);while(!value.empty()&&value[0]==' ')value.erase(0,1);}
    }
    void button(Rect r,string label,function<void()> action,bool enabled=true,bool active=false){
        fill(r,active?accent:paper);border(r,enabled?line:bg);
        int limit=max(3,(r.w-24)/9);string shown=label.size()>size_t(limit)?label.substr(0,limit-3)+"...":label;
        text(r.x+12,r.y+r.h/2+5,shown,enabled?(active?white:ink):muted);
        buttons.push_back({r,move(label),move(action),enabled});
    }
    void execute(const string& label,const function<void()>& operation){
        try{operation();feedback=label;error=false;}catch(const exception& e){feedback=e.what();error=true;}
    }
    void listFiles(){files.clear();page=0;for(const auto& p:filesystem::directory_iterator("saves")){
        if(p.is_regular_file()&&p.path().extension()==".save")files.push_back(p.path().string());}sort(files.begin(),files.end());}
    void openFile(const string& mode){modal=mode;execute("Select a file or edit its path.",[&]{listFiles();});}
    void fileAction(){
        bool ok=false;execute(modal=="save"?"Game saved: "+path:"Game loaded: "+path,[&]{
            if(modal=="save")game.save(path);else game.load(path);ok=true;});
        if(ok)modal.clear();
    }
    void stone(int x,int y,int c,int radius){
        XSetForeground(display,gc,c==1?black:white);XFillArc(display,frame,gc,x-radius,y-radius,2*radius,2*radius,0,360*64);
        XSetForeground(display,gc,c==1?ink:muted);XDrawArc(display,frame,gc,x-radius,y-radius,2*radius,2*radius,0,360*64);
        XSetForeground(display,gc,c==1?muted:paper);XDrawArc(display,frame,gc,x-radius+3,y-radius+3,2*radius-6,2*radius-6,45*64,90*64);
    }
    void drawBoard(){
        int n=game.exists()?game.state().size:selectedSize;
        side=min(width-400,height-270);bx=50+(width-350-100-side)/2;by=125;step=double(side)/(n-1);
        fill({bx-24,by-24,side+48,side+48},boardColor);
        for(int i=0;i<n;++i){int p=int(i*step);rule(bx+p,by,bx+p,by+side,line);rule(bx,by+p,bx+side,by+p,line);
            text(bx+p-5,by+side+45,to_string(i+1),muted);text(bx-43,by+side-p+5,to_string(i+1),muted);}
        if(game.exists())for(int y=1;y<=n;++y)for(int x=1;x<=n;++x){int c=game.state().cells[(y-1)*n+x-1];
            if(c)stone(bx+int((x-1)*step),by+side-int((y-1)*step),c,max(7,int(step*.40)));}
    }
    void drawModal(){
        buttons.clear();int x=(width-620)/2,y=(height-480)/2;
        fill({x-8,y-8,636,496},line);fill({x,y,620,480},paper);
        if(modal=="restart"||modal=="resign"){
            text(x+25,y+40,modal=="restart"?"Restart current game?":"Resign this game?",ink);
            wrapped(x+25,y+85,modal=="restart"?"The current board and undo counter will be cleared.":"The current player will lose immediately.",57,muted);
            button({x+25,y+170,160,42},"Confirm",[&]{string action=modal;modal.clear();execute(action,[&]{if(action=="restart")game.restart();else game.act({"resign"});});});
            button({x+205,y+170,160,42},"Cancel",[&]{modal.clear();});return;
        }
        text(x+25,y+35,modal=="save"?"Save game":"Load game",ink);
        text(x+25,y+68,"File path (click a saved game or type)",muted);
        fill({x+25,y+82,570,38},bg);border({x+25,y+82,570,38},accent);
        string visible=path.size()>60?"..."+path.substr(path.size()-57):path;text(x+34,y+107,visible+"_",ink);
        for(size_t k=page;k<min(files.size(),page+6);++k){string file=files[k];button({x+25,y+135+int(k-page)*32,570,28},file,[this,file]{path=file;});}
        button({x+25,y+338,90,32},"Previous",[&]{page=page>=6?page-6:0;},page>0);
        button({x+125,y+338,90,32},"Next",[&]{page+=6;},page+6<files.size());
        wrapped(x+25,y+395,error?feedback:"Save replaces an existing file with the same path.",62,error?danger:muted,2);
        button({x+330,y+425,125,36},modal=="save"?"Save":"Load",[&]{fileAction();});
        button({x+470,y+425,125,36},"Cancel",[&]{modal.clear();});
    }
    void draw(){
        if(frame)XFreePixmap(display,frame);
        frame=XCreatePixmap(display,window,width,height,DefaultDepth(display,0));buttons.clear();fill({0,0,width,height},bg);
        text(35,38,"BOARD ARENA",ink);text(35,66,"GOMOKU  /  GO",accent);rule(30,85,width-30,85,line);
        drawBoard();int x=width-305,y=115;
        text(x,y,"NEW MATCH",muted);
        button({x,y+17,125,38},"Gomoku",[&]{selected="gomoku";},true,selected=="gomoku");
        button({x+135,y+17,125,38},"Go",[&]{selected="go";},true,selected=="go");
        text(x,y+85,"Board size",muted);
        button({x,y+101,50,36},"-",[&]{--selectedSize;},selectedSize>8);
        text(x+78,y+125,to_string(selectedSize)+" x "+to_string(selectedSize),ink);
        button({x+210,y+101,50,36},"+",[&]{++selectedSize;},selectedSize<19);
        bool active=game.exists()&&!game.state().ended;
        button({x,y+151,260,40},"Start game",[&]{execute("New match started.",[&]{game.start(selected,selectedSize);});},!active,true);
        rule(x,y+212,x+260,y+212,line);
        string state=game.exists()?(game.state().ended?"MATCH FINISHED":game.state().turn==1?"BLACK TO PLAY":"WHITE TO PLAY"):"READY";
        text(x,y+242,state,accent);
        if(game.exists()){
            text(x,y+269,game.type()+" | "+to_string(game.state().size)+" x "+to_string(game.state().size),ink);
            text(x,y+294,"Moves "+to_string(game.moves())+" | Undo "+to_string(game.undos())+"/3",muted);
            if(!game.state().ended)stone(x+240,y+238,game.state().turn,12);
        }
        button({x,y+315,125,38},"Undo",[&]{execute("Last action undone.",[&]{game.undo();});},game.exists()&&game.moves()>0&&game.undos()<3);
        button({x+135,y+315,125,38},"Pass",[&]{execute("Player passed.",[&]{game.act({"pass"});});},active&&game.type()=="go");
        button({x,y+363,125,38},"Restart",[&]{modal="restart";},game.exists());
        button({x+135,y+363,125,38},"Resign",[&]{modal="resign";},active);
        button({x,y+411,125,38},"Save",[&]{openFile("save");},game.exists());
        button({x+135,y+411,125,38},"Load",[&]{openFile("load");});
        button({x,y+459,260,36},hints?"[x] Operation hints":"[ ] Operation hints",[&]{hints=!hints;});
        if(hints)wrapped(x,y+523,"Click an intersection to play. Black starts. Go: capture dead stones before passing twice. White komi: 7.5.",29,muted,5);
        int fy=height-60;
        if(game.exists()&&game.state().ended)wrapped(35,fy-30,game.state().result,(width-80)/9,accent,2);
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
        execute("Played at ("+to_string(gx)+", "+to_string(gy)+").",[&]{game.act({"play",gx,gy});});
    }
public:
    GuiClient(){
        display=XOpenDisplay(nullptr);require(display,"No display. Use ssh -X A100 or run in a graphical desktop.");
        window=XCreateSimpleWindow(display,DefaultRootWindow(display),0,0,width,height,0,0,0);
        XStoreName(display,window,"Board Arena - Gomoku and Go");
        XSizeHints size{};size.flags=PMinSize;size.min_width=1000;size.min_height=800;XSetWMNormalHints(display,window,&size);
        XSelectInput(display,window,ExposureMask|ButtonPressMask|KeyPressMask|StructureNotifyMask);
        closeMessage=XInternAtom(display,"WM_DELETE_WINDOW",False);XSetWMProtocols(display,window,&closeMessage,1);
        Cursor cursor=XCreateFontCursor(display,XC_left_ptr);XDefineCursor(display,window,cursor);XFreeCursor(display,cursor);
        gc=XCreateGC(display,window,0,nullptr);font=XLoadQueryFont(display,"-misc-fixed-medium-r-normal--15-140-75-75-c-90-iso8859-1");if(!font)font=XLoadQueryFont(display,"9x15");if(!font)font=XLoadQueryFont(display,"fixed");if(font)XSetFont(display,gc,font->fid);
        bg=color("#f1f4f3");paper=color("#ffffff");boardColor=color("#e2e9e1");ink=color("#202b28");muted=color("#65716c");accent=color("#136c56");line=color("#a0afa5");danger=color("#a72d35");white=color("#fafafa");black=color("#18201d");
        XMapWindow(display,window);
    }
    ~GuiClient(){if(display){if(frame)XFreePixmap(display,frame);if(font)XFreeFont(display,font);XFreeGC(display,gc);XDestroyWindow(display,window);XCloseDisplay(display);}}
    void run(){while(running){XEvent e;XNextEvent(display,&e);
        if(e.type==ClientMessage&&Atom(e.xclient.data.l[0])==closeMessage)running=false;
        else if(e.type==ConfigureNotify){width=max(1000,e.xconfigure.width);height=max(800,e.xconfigure.height);}
        else if(e.type==ButtonPress&&e.xbutton.button==Button1)click(e.xbutton.x,e.xbutton.y);
        else if(e.type==KeyPress&&!modal.empty()){
            char s[64];KeySym key;int n=XLookupString(&e.xkey,s,sizeof(s),&key,nullptr);
            if(key==XK_Escape)modal.clear();
            else if(modal=="save"||modal=="load"){
                if(key==XK_BackSpace){if(!path.empty())path.pop_back();}
                else if((e.xkey.state&ControlMask)&&(key==XK_a||key==XK_A))path.clear();
                else if(key==XK_Return)fileAction();
                else if(n>0&&path.size()+n<512)for(int i=0;i<n;++i)if(s[i]>=32&&s[i]<127)path+=s[i];
            }
        }
        if(running)draw();
    }}
};
int main(){signal(SIGPIPE,SIG_IGN);try{GuiClient().run();}catch(const exception& e){cerr<<"Fatal: "<<e.what()<<'\n';return 1;}}
