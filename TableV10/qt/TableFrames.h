#pragma once
#include <QImage>
#include <QPainter>
#include <QRect>
#include <QVector>
#include <QColor>
namespace TableFrames {
struct Frame { int page; QRect source; };
inline Frame action(int f) {
    if(f<0 || f>=60) return {-1,QRect()};
    return {f/20,QRect((f%4)*768,((f%20)/4)*432,768,432)};
}
inline Frame dealer(int f) {
    if(f<0 || f>=117) return {-1,QRect()};
    return {f/40,QRect((f%5)*644,((f%40)/5)*332,644,332)};
}
// -1 means playback has ended. Read durationMs from the selected clip.
inline int indexAt(const QVector<int>& durationMs, qint64 elapsedMs) {
    if(elapsedMs<0) return -1;
    for(int i=0;i<durationMs.size();++i){
        elapsedMs-=durationMs.at(i);
        if(elapsedMs<0) return i;
    }
    return -1;
}
inline bool hit(const QImage& img, const QRect& dst, const QPoint& logical) {
    if(img.isNull() || dst.isEmpty() || !dst.contains(logical)) return false;
    int x=(logical.x()-dst.x())*img.width()/dst.width();
    int y=(logical.y()-dst.y())*img.height()/dst.height();
    return qAlpha(img.pixel(x,y))>=80;
}
// Cache this outline-only image for each icon. Draw the source on top.
inline QImage outline(const QImage& src, int radius=2) {
    if(src.isNull() || radius<1) return QImage();
    QImage out(src.size(),QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    const QRgb gold=qRgb(245,207,130);
    for(int y=0;y<src.height();++y)for(int x=0;x<src.width();++x){
        if(qAlpha(src.pixel(x,y))>=80) continue;
        bool edge=false;
        for(int j=-radius;j<=radius && !edge;++j)
            for(int i=-radius;i<=radius;++i)
                if(i*i+j*j<=radius*radius && src.valid(x+i,y+j)
                   && qAlpha(src.pixel(x+i,y+j))>=80){edge=true;break;}
        if(edge) out.setPixel(x,y,gold);
    }
    return out;
}
inline void paint(QPainter& painter,const QRect& dst,const QImage& page,const Frame& f){
    if(f.page<0 || !page.rect().contains(f.source)) return;
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform,false);
    painter.drawImage(dst,page,f.source);
    painter.restore();
}
}
