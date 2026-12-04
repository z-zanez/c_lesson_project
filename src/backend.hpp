#pragma once
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>

using namespace std;
inline void require(bool ok,const string& message){if(!ok) throw runtime_error(message);}
struct Action {string type; int x=0,y=0;};
struct Position {int size=8,turn=1,passes=0; vector<int> cells; bool ended=false; string result;};

// Adapter: one persistent GNU Go process, accessed through GTP pipes.
class GoEngine {
    pid_t pid=-1; FILE *input=nullptr,*output=nullptr;
public:
    GoEngine(){
        int a[2],b[2]; require(pipe(a)==0,"pipe failed");
        if(pipe(b)!=0){close(a[0]);close(a[1]);throw runtime_error("pipe failed");}
        pid=fork();
        if(pid==0){dup2(a[0],0);dup2(b[1],1);close(a[0]);close(a[1]);close(b[0]);close(b[1]);
            execl("vendor/root/usr/games/gnugo","gnugo","--mode","gtp","--chinese-rules","--positional-superko","--forbid-suicide","--level","1",nullptr);_exit(127);}
        close(a[0]);close(b[1]);require(pid>0,"fork failed");
        input=fdopen(a[1],"w");output=fdopen(b[0],"r");
        require(input&&output,"fdopen failed");command("protocol_version");
    }
    GoEngine(const GoEngine&)=delete;
    ~GoEngine(){if(input)fclose(input);if(output)fclose(output);if(pid>0){kill(pid,SIGTERM);waitpid(pid,nullptr,0);}}
    string command(const string& cmd){
        require(fprintf(input,"%s\n",cmd.c_str())>=0&&fflush(input)==0,"engine write failed");
        string response; char* line=nullptr;size_t cap=0;
        while(true){auto n=getline(&line,&cap,output);if(n<0){free(line);throw runtime_error("engine disconnected");}
            string s(line);if(s=="\n"||s=="\r\n")break;response+=s;}
        free(line);require(!response.empty()&&response[0]=='=',"illegal Go move / engine: "+response);
        auto start=response.find_first_not_of("= \n\r");if(start==string::npos)return "";
        auto end=response.find_last_not_of(" \n\r");return response.substr(start,end-start+1);
    }
    static string vertex(int x,int y){return string(1,char('A'+x-1+(x>=9)))+to_string(y);}
    void reset(int n){command("boardsize "+to_string(n));command("clear_board");command("komi 7.5");}
    void sync(Position& p){
        fill(p.cells.begin(),p.cells.end(),0);
        for(int c=1;c<=2;++c){istringstream in(command(string("list_stones ")+(c==1?"black":"white")));string v;
            while(in>>v){int x=v[0]-'A'+1-(v[0]>'I');int y=stoi(v.substr(1));p.cells[(y-1)*p.size+x-1]=c;}}
    }
};

class Rules {
public: virtual ~Rules()=default;
    virtual string name()const=0;
    virtual void reset(int size)=0;
    virtual void play(Position& p,const Action& a)=0;
};
class GomokuRules final: public Rules {
public:
    string name()const override{return "gomoku";}
    void reset(int)override{}
    void play(Position& p,const Action& a)override{
        require(a.type=="play","Gomoku does not allow pass");
        int x=a.x-1,y=a.y-1;require(p.cells[y*p.size+x]==0,"intersection occupied");
        p.cells[y*p.size+x]=p.turn;
        for(auto d:array<array<int,2>,4>{{{1,0},{0,1},{1,1},{1,-1}}}){
            int count=1;
            for(int sign:{-1,1})for(int k=1;;++k){int xx=x+sign*k*d[0],yy=y+sign*k*d[1];
                if(xx<0||yy<0||xx>=p.size||yy>=p.size||p.cells[yy*p.size+xx]!=p.turn)break;
                ++count;}
            if(count>=5){p.ended=true;p.result=p.turn==1?"BLACK wins (five or more)":"WHITE wins (five or more)";}
        }
        if(!p.ended&&find(p.cells.begin(),p.cells.end(),0)==p.cells.end()){p.ended=true;p.result="DRAW: full board";}
    }
};
class GoRules final: public Rules {
    GoEngine engine;
    static string areaScore(const Position& p){
        array<int,3> area{};vector<bool> seen(p.cells.size());
        for(int i=0;i<int(p.cells.size());++i){
            if(p.cells[i]){++area[p.cells[i]];continue;}
            if(seen[i])continue;
            vector<int> region{i};seen[i]=true;int border=0;
            for(size_t k=0;k<region.size();++k){int at=region[k],x=at%p.size,y=at/p.size;
                for(auto d:array<array<int,2>,4>{{{1,0},{-1,0},{0,1},{0,-1}}}){
                    int xx=x+d[0],yy=y+d[1];if(xx<0||yy<0||xx>=p.size||yy>=p.size)continue;
                    int next=yy*p.size+xx;
                    if(p.cells[next])border|=p.cells[next];
                    else if(!seen[next]){seen[next]=true;region.push_back(next);}
                }
            }
            if(border==1||border==2)area[border]+=int(region.size());
        }
        double white=area[2]+7.5;ostringstream out;
        out<<"BLACK "<<area[1]<<" / WHITE "<<area[2]<<" + 7.5 = "<<white<<"; "
           <<(area[1]>white?"BLACK":"WHITE")<<" wins by "<<abs(area[1]-white);
        return out.str();
    }
public:
    string name()const override{return "go";}
    vector<Action> legal(int turn){vector<Action> moves;istringstream in(engine.command(string("all_legal ")+(turn==1?"black":"white")));string v;while(in>>v)moves.push_back({"play",v[0]-'A'+1-(v[0]>'I'),stoi(v.substr(1))});return moves;}
    void reset(int n)override{engine.reset(n);}
    void play(Position& p,const Action& a)override{
        string color=p.turn==1?"black":"white";
        engine.command("play "+color+" "+(a.type=="pass"?"pass":GoEngine::vertex(a.x,a.y)));
        p.passes=a.type=="pass"?p.passes+1:0;engine.sync(p);
        bool noMoves=false;
        if(p.passes<2)noMoves=engine.command("all_legal black").empty()&&engine.command("all_legal white").empty();
        if(p.passes>=2||noMoves){p.result="Area score: "+areaScore(p);p.ended=true;}
    }
};

// Facade + replayable Command history. All validation remains in the backend.
class GameSession {
    GomokuRules gomoku; GoRules go;
    Rules* rules=nullptr;
    Position position;
    vector<Action> history;
    int undoUsed=0;
    void apply(const Action& a){
        require(rules&&!position.ended,"no active game");
        if(a.type=="resign"){position.ended=true;position.result=position.turn==1?"WHITE wins (BLACK resigned)":"BLACK wins (WHITE resigned)";return;}
        require(a.type=="play"||a.type=="pass","invalid action");
        if(a.type=="play")require(a.x>=1&&a.y>=1&&a.x<=position.size&&a.y<=position.size,"coordinates outside board");
        rules->play(position,a);position.turn=3-position.turn;
    }
    void rebuild(const vector<Action>& actions){
        position=Position{position.size,1,0,vector<int>(position.size*position.size),false,""};
        rules->reset(position.size);history.clear();
        for(const auto& a:actions){apply(a);history.push_back(a);}
    }
public:
    bool exists()const{return rules!=nullptr;}
    const Position& state()const{return position;}
    string type()const{return rules?rules->name():"none";}
    int moves()const{return int(history.size());}
    int undos()const{return undoUsed;}
    vector<Action> legal(){if(!exists()||position.ended)return {};if(type()=="go")return go.legal(position.turn);vector<Action> moves;for(int y=1;y<=position.size;++y)for(int x=1;x<=position.size;++x)if(!position.cells[(y-1)*position.size+x-1])moves.push_back({"play",x,y});return moves;}
    void start(const string& type,int n,bool restart=false){
        require(type=="go"||type=="gomoku","type must be go or gomoku");
        require(n>=8&&n<=19,"board size must be 8..19");
        require(restart||!rules||position.ended,"game active: use restart");
        rules=type=="go"?static_cast<Rules*>(&go):static_cast<Rules*>(&gomoku);
        position.size=n;rebuild({});undoUsed=0;
    }
    void restart(){require(exists(),"no game to restart");start(type(),position.size,true);}
    void act(const Action& a){
        auto old=history;
        try{apply(a);history.push_back(a);}catch(...){if(rules)rebuild(old);throw;}
    }
    void undo(){require(exists()&&!history.empty(),"nothing to undo");require(undoUsed<3,"undo limit reached (3 per game)");
        auto actions=history;actions.pop_back();rebuild(actions);++undoUsed;}
    void save(const string& path)const{
        require(exists(),"no game to save");require(!path.empty(),"empty filename");
        // Exclusive temporary file in the destination directory, then atomic rename.
        string tmp=path+".tmp.XXXXXX";vector<char> buf(tmp.begin(),tmp.end());buf.push_back(0);
        int fd=mkstemp(buf.data());require(fd>=0,"cannot create save file");
        ostringstream s;s<<"OOP_BOARD 1\n"<<type()<<' '<<position.size<<' '<<undoUsed<<' '<<history.size()<<'\n';
        for(auto a:history)s<<a.type<<' '<<a.x<<' '<<a.y<<'\n';
        string data=s.str();size_t off=0;bool ok=true;
        while(off<data.size()){ssize_t n=write(fd,data.data()+off,data.size()-off);if(n<=0){ok=false;break;}off+=size_t(n);}
        if(fsync(fd)!=0)ok=false;
        if(close(fd)!=0)ok=false;
        if(ok&&rename(buf.data(),path.c_str())==0)return;
        unlink(buf.data());throw runtime_error("save failed");
    }
    void load(const string& path){
        ifstream in(path);require(bool(in),"cannot open save");string magic,kind,extra;int version,n,u;long count;
        require(bool(in>>magic>>version>>kind>>n>>u>>count),"truncated save header");
        require(magic=="OOP_BOARD"&&version==1,"unsupported save format");
        require((kind=="go"||kind=="gomoku")&&n>=8&&n<=19&&u>=0&&u<=3&&count>=0&&count<=10000,"invalid save header");
        vector<Action> actions;
        for(long i=0;i<count;++i){Action a;require(bool(in>>a.type>>a.x>>a.y),"truncated action");
            require(a.type=="play"||a.type=="pass"||a.type=="resign","unknown saved action");
            require(a.type=="play"||(a.x==0&&a.y==0),"invalid non-move coordinates");actions.push_back(a);}
        require(!(in>>extra),"trailing data in save");
        auto oldRules=rules;auto oldPosition=position;auto oldHistory=history;int oldUndo=undoUsed;
        try{start(kind,n,true);rebuild(actions);undoUsed=u;}
        catch(...){rules=oldRules;position=oldPosition;undoUsed=oldUndo;if(rules)rebuild(oldHistory);else history.clear();throw;}
    }
};

