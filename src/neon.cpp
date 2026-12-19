// SPARC-72 の候補抽出後のサンプルを全列挙してDPの目的値を検算
#include <cmath>
#include <algorithm>
#include <cstdio>
double solve(int mask,int time,int budget,bool rumor){
    const double gap[]={1.4,2.1,.5,1.2}; // A,B,C,E の閾値 - 更新後スコア
    const int h[]={4,6,9}, cost[]={4,14,26};
    const double boost[]={.5,1.1,1.7};
    double best=0;
    for(int i=0;i<4;i++)if(!(mask>>i&1)){
        double rep=1;
        if(rumor)for(int j=0;j<4;j++)if(mask>>j&1)
            rep*=(i<2 && j<2)?.25:.95;
        for(int m=0;m<3;m++)if(time>=h[m]&&budget>=cost[m]){
            double p=rep/(1+std::exp(gap[i]-boost[m]));
            best=std::max(best,p+(1-p)*solve(mask|(1<<i),time-h[m],budget-cost[m],rumor));
        }
    }
    return best;
}
int main(){
    for(bool r:{true,false})std::printf("rumor=%d %.2f%%\n",r,100*solve(0,36,30,r));
}
