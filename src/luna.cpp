// CMCA の判定ロジックを再構成。交流希望・自分の意思・本人の返答を順に読む
#include <iostream>
#include <string>
using namespace std;
int main(){
    int n,t=72,b=3000;
    if(!(cin>>n)||n<0)return 1;
    while(n--){
        int h,c; string a,s,r;
        if(!(cin>>h>>c)||h<0||c<0)return 1;
        if(h>t||c>b)continue;
        if(!(cin>>a))return 1;
        if(a=="NO")continue;
        if(a!="YES")return 1;
        t-=h;b-=c;
        if(!(cin>>s))return 1;
        if(s=="NO")continue;
        if(s!="YES"||!(cin>>r))return 1;
        if(r=="YES"){cout<<"SUCCESS\n";return 0;}
        if(r!="NO"&&r!="PENDING")return 1;
        cout<<r<<'\n';
    }
    cout<<"END\n";
}
