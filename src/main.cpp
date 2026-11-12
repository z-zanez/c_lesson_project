#include "backend.hpp"

class Component {
public:virtual ~Component()=default;virtual void render(const GameSession&,bool)const=0;
};
class Status final:public Component {
    void render(const GameSession& g,bool)const override{
        cout<<"=== Board Arena | "<<g.type()<<" ===\n";
        if(!g.exists()){cout<<"No game. start gomoku 8 / start go 9\n";return;}
        const auto& p=g.state();cout<<"Size "<<p.size<<" | actions "<<g.moves()<<" | undo "<<g.undos()<<"/3 | passes "<<p.passes<<"\n";
        cout<<(p.ended?"ENDED: "+p.result:string("Turn: ")+(p.turn==1?"BLACK [X]":"WHITE [O]"))<<"\n";
    }
};
class Board final:public Component {
    void render(const GameSession& g,bool)const override{
        if(!g.exists())return;
        const auto& p=g.state();cout<<"   ";for(int x=1;x<=p.size;++x)cout<<setw(3)<<x;cout<<'\n';
        for(int y=p.size;y>=1;--y){cout<<setw(3)<<y;for(int x=1;x<=p.size;++x)cout<<setw(3)<<".XO"[p.cells[(y-1)*p.size+x-1]];cout<<'\n';}
    }
};
class Hints final:public Component {
public:
    void render(const GameSession&,bool visible)const override{
        if(visible)cout<<"start go|gomoku 8..19 | restart | play x y | pass (Go)\nundo (3/game) | resign | save/load \"file\" | hints on/off | show | help | quit\n";
    }
};
class ConsoleView {
    vector<unique_ptr<Component>> parts;
public:void add(unique_ptr<Component> p){parts.push_back(move(p));}
    void render(const GameSession& g,bool hints)const{for(const auto& p:parts)p->render(g,hints);}
};
class ViewBuilder {
    ConsoleView view;
public:ViewBuilder& status(){view.add(make_unique<Status>());return *this;}
    ViewBuilder& board(){view.add(make_unique<Board>());return *this;}
    ViewBuilder& hints(){view.add(make_unique<Hints>());return *this;}
    ConsoleView build(){return move(view);}
};
class ConsoleClient {
    GameSession game;ConsoleView view;bool hints=true;
    static void end(istringstream& in){string s;require(!(in>>s),"too many arguments");}
public:
    ConsoleClient():view(ViewBuilder().status().board().hints().build()){}
    void run(){string line;view.render(game,hints);
        while(cout<<"arena> "&&getline(cin,line)){
            try{require(line.size()<=4096,"command too long");istringstream in(line);string cmd,arg;int x,y;if(!(in>>cmd))continue;
                if(cmd=="quit"){end(in);cout<<"Bye\n";break;}
                else if(cmd=="start"){require(bool(in>>arg>>x),"start go|gomoku size");end(in);game.start(arg,x);}
                else if(cmd=="play"){require(bool(in>>x>>y),"play x y (integers)");end(in);game.act({"play",x,y});}
                else if(cmd=="pass"||cmd=="resign"){end(in);game.act({cmd});}
                else if(cmd=="restart"){end(in);game.restart();}
                else if(cmd=="undo"){end(in);game.undo();}
                else if(cmd=="save"||cmd=="load"){require(bool(in>>quoted(arg)),"filename required");end(in);if(cmd=="save")game.save(arg);else game.load(arg);}
                else if(cmd=="hints"){require(bool(in>>arg)&&(arg=="on"||arg=="off"),"hints on|off");end(in);hints=arg=="on";}
                else if(cmd=="help"){end(in);Hints().render(game,true);}
                else if(cmd=="show"){end(in);}
                else throw runtime_error("unknown command; type help");
                cout<<"OK: "<<line<<'\n';
            }catch(const exception& e){cout<<"ERROR: "<<e.what()<<'\n';}
            view.render(game,hints);
        }
    }
};
int main(){signal(SIGPIPE,SIG_IGN);try{ConsoleClient().run();}catch(const exception& e){cerr<<"Fatal: "<<e.what()<<'\n';return 1;}}
