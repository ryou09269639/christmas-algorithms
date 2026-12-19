// CAGD の選択処理を再構成。入力は 1=好意的、0=中立、-1=拒否
#include <iostream>
struct Person { double w=.3; int chats=0, meets=0; bool closed=false; };
int main(){
    Person a[3];
    int t=0,b=2500,x;
    while(t<36){
        int id=-1; double best=-1; bool meet=false;
        for(int i=0;i<3;i++){
            auto c=a[i];
            if(!c.closed && c.chats>=5 && c.meets && c.w>=.7 && c.w>best)
                best=c.w,id=i;
        }
        if(id>=0){
            std::cout<<t<<"h confess "<<char('A'+id)<<" remaining="<<b<<"\n";
            if(!(std::cin>>x))return 1;
            if(x>0){std::cout<<"SUCCESS\n";return 0;}
            a[id].closed=true; ++t; continue;
        }
        for(int i=0;i<3;i++){
            auto c=a[i]; if(c.closed)continue;
            double chat=.05*(1-c.w)/(1+.5*c.chats), date=.15*(1-c.w)/5;
            if(chat>best)best=chat,id=i,meet=false;
            if(c.chats>=3 && c.meets<2 && b>=1000 && t+3<=36 && date>best)
                best=date,id=i,meet=true;
        }
        if(id<0)break;
        auto& c=a[id];
        if(meet){++c.meets;b-=1000;t+=3;}else{++c.chats;++t;}
        if(!(std::cin>>x))return 1;
        if(x>0)c.w+=.1*(1-c.w);else if(x<0)c.closed=true;
        std::cout<<t<<"h "<<char('A'+id)<<(meet?" meet ":" chat ")<<c.w<<"\n";
    }
    std::cout<<"END\n";
}
