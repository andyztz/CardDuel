#pragma once
#include <algorithm>
#include <cstdint>
namespace tableui {
struct Counts {
    int live, blank;
    bool operator==(const Counts& c)const {return live==c.live && blank==c.blank;}
};
class Counter {
    struct Row { int from=0,to=0; std::int64_t start=0; bool boot=false; };
    Row rows[2];
    bool ready=false;
    static int duration(const Row& r){return r.boot?540:200;}
public:
    enum Sprite {Housing,Digits,Lights};
    using Time=std::int64_t;
    Counts target() const {return {rows[0].to,rows[1].to};}
    bool sync(Counts c,Time now,bool newRound=false){
        if(c.live<0||c.blank<0||c.live>99||c.blank>99) return false;
        for(int i=0;i<2;i++){
            Row& r=rows[i];int next=i?c.blank:c.live;
            if(newRound||!ready||next!=r.to){
                r.from=newRound?0:r.to;r.to=next;r.start=now;r.boot=newRound;
                if(!ready&&!newRound)r.from=next;
            }
        }
        ready=true;return true;
    }
    void reset(){*this=Counter();}
    bool animating(Time now)const{
        for(const auto& r:rows)if((r.boot||r.from!=r.to)&&now-r.start<duration(r))return true;
        return false;
    }
    // Callback arguments: sprite, source x/y/w/h, destination x/y/w/h, opacity 0..255.
    template<class Draw> void draw(Time now,Draw blit)const{
        if(!ready)return;
        blit(Housing,0,0,172,138,0,0,172,138,255);
        for(int i=0;i<2;i++){
            const auto& r=rows[i];int y=25+44*i;
            int t=int(std::max<Time>(0,std::min<Time>(duration(r),now-r.start)));
            bool boot=r.boot&&t<540;
            int lamp=r.to?i+1:0;
            if(boot)lamp=(t/90)%2?0:i+1;
            blit(Lights,10*lamp,0,10,10,56,y,10,10,255);
            for(int j=0;j<2;j++){
                int div=j?1:10, x=87+j*26;
                int a=(r.from/div)%10,b=(r.to/div)%10,step=t,period=200;
                if(boot){period=90;step=t%period;int k=t/period;a=(k*3+j+i)%10;if(k==0)a=0;b=k==5?b:((k+1)*3+j+i)%10;}
                int alpha=(!r.to&&!boot)?148:255;
                auto half=[&](int num,int side,int h,int opacity){
                    if(h>0)blit(Digits,num*24,i*32+side*16,24,16,x,y+16-(side?0:h),24,h,opacity);
                };
                if(a==b||step>=period){
                    blit(Digits,24*b,i*32,24,32,x,y,24,32,alpha);continue;
                }
                half(b,0,16,alpha);half(a,1,16,255);
                int phase=step*8/period;
                if(phase<4)half(a,0,14-phase*4,255);
                else half(b,1,2+(phase-4)*4,alpha);
            }
        }
    }
};
}
