#pragma once
#include "Counter.h"
#include <QPainter>
#include <QElapsedTimer>
#include <QImage>
#include <QRect>
namespace tableui {
// Own this member for the lifetime of the game view. Call from the GUI thread.
class QtCounter {
    Counter model;
    QElapsedTimer clock;
    QImage img[3];
public:
    QtCounter(){clock.start();}
    bool load(const QString &prefix=QStringLiteral(":/flipcounter/")){
        img[0]=QImage(prefix+QStringLiteral("housing.png"));
        img[1]=QImage(prefix+QStringLiteral("digits.png"));
        img[2]=QImage(prefix+QStringLiteral("lights.png"));
        return img[0].size()==QSize(172,138)&&img[1].size()==QSize(240,64)&&img[2].size()==QSize(30,10);
    }
    bool commit(Counts c,bool newRound=false){return model.sync(c,clock.elapsed(),newRound);}
    Counts target()const{return model.target();}
    bool animating()const{return model.animating(clock.elapsed());}
    void reset(){model.reset();}
    // Render after every full-scene pass. Pass the latest authoritative HUD snapshot.
    void paint(QPainter &p,Counts current,QPoint origin=QPoint(575,157)){
        const auto now=clock.elapsed();
        bool valid=model.sync(current,now);
        p.save();p.translate(origin);p.setRenderHint(QPainter::SmoothPixmapTransform,false);
        if(!valid||img[0].isNull()||img[1].isNull()||img[2].isNull()){
            p.fillRect(QRect(5,8,151,113),QColor(8,20,20));p.setPen(QColor(245,207,130));
            p.drawText(QRect(5,8,151,113),Qt::AlignCenter,
                       QString::fromUtf8("实弹  %1\n空包弹  %2").arg(current.live).arg(current.blank));
        }else{
            qreal initial=p.opacity();
            model.draw(now,[&](Counter::Sprite s,int u,int v,int w,int h,int x,int y,int dw,int dh,int a){
                p.setOpacity(initial*a/255.0);
                p.drawImage(QRect(x,y,dw,dh),img[s],QRect(u,v,w,h));
            });
        }
        p.restore();
    }
};
}
