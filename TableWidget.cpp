#include "TableWidget.h"
#include "TableV10/qt/TableFrames.h"
#include <QFile>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonArray>
#include <QMouseEvent>
#include <QThreadPool>
#include <QRegion>
#include <atomic>
#include <numeric>

namespace
{
const QString root = QStringLiteral(":/table_v10/");
const QRect canvas(0, 0, 768, 432);
const QRect selfMark(336, 357, 96, 36);
constexpr int dropFrameMs=50, dropFrames=40;
const QColor gold("#F5CF82");

QJsonObject json(const QString& name)
{
    QFile file(root + name);
    if (file.open(QIODevice::ReadOnly))
    {
        auto doc = QJsonDocument::fromJson(file.readAll());
        if (doc.isObject()) return doc.object();
    }
    qWarning() << "V10 JSON:" << file.fileName();
    return {};
}

QImage loadImage(const QString& name)
{
    QImage image(root + name);
    if (image.isNull()) qWarning() << "V10 PNG:" << root + name;
    return image.convertToFormat(QImage::Format_ARGB32);
}

QRect rectOf(QJsonValue value)
{
    auto a = value.toArray();
    return {a.at(0).toInt(), a.at(1).toInt(), a.at(2).toInt(), a.at(3).toInt()};
}

QVector<int> intList(QJsonValue value)
{
    QVector<int> result;
    for (auto v : value.toArray()) result.append(v.toInt());
    return result;
}

int sum(const QVector<int>& times, int end)
{
    return std::accumulate(times.begin(), times.begin() + qMin(end, int(times.size())), 0);
}

QImage fit(const QImage& image, const QSize& box)
{
    if (image.isNull()) return {};
    QRect bounds;
    for (int y=0; y<image.height(); ++y)
        for (int x=0; x<image.width(); ++x)
            if (qAlpha(image.pixel(x,y)) > 0) bounds |= QRect(x,y,1,1);
    return image.copy(bounds).scaled(box, Qt::KeepAspectRatio, Qt::FastTransformation);
}

// 只在轮廓变化时构造金边，输入包含透明留白，命中检测仍用原图 Alpha。
QImage outline(const QImage& src)
{
    if (src.isNull()) return {};
    QImage padded(src.size() + QSize(4,4), QImage::Format_ARGB32);
    padded.fill(Qt::transparent);
    QPainter p(&padded);
    p.drawImage(2,2,src);
    p.end();
    return TableFrames::outline(padded);
}
}

// 任务只持有自己的 QImage 数据，不捕获窗口。取消或销毁窗口后旧任务不能回写新一局。
struct TableWidget::Load
{
    std::atomic_bool done{false}, canceled{false};
    QVector<QImage> images, crt;
    bool ok = true;

    void pages(const QJsonArray& files, QSize expected)
    {
        if (files.size()!=3) ok=false;
        for (const auto& file : files)
        {
            if (canceled) return;
            auto image = loadImage(file.toString());
            if (image.size() != expected)
            {
                qWarning() << "V10 atlas:" << root + file.toString();
                ok = false;
                return;
            }
            images.push_back(image);
        }
    }
    void gif(QVector<QImage>& out, QString path, int start, int end, QRect crop = {})
    {
        // Qt GIF 解码器先合成增量帧。灰色镜片从头解码，丢弃红色段，不依赖随机跳帧。
        QImageReader reader(root + path, "gif");
        for (int i=0; i<=end && !canceled; ++i)
        {
            QImage image = reader.read();
            if (image.size()!=canvas.size())
            {
                qWarning() << "V10 GIF:" << root + path << i << reader.errorString();
                ok=false;
                return;
            }
            if (i>=start)
                out.push_back((crop.isEmpty() ? image : image.copy(crop)).convertToFormat(QImage::Format_ARGB32));
        }
    }
};

TableWidget::TableWidget(int maxHealth, QWidget* parent)
    : QWidget(parent), maxHealth_(maxHealth), manifest_(json("manifest.json"))
{
    setMinimumSize(480,270);
    if (!counter_.load()) qWarning() << "FlipCounter: missing images under :/flipcounter/";
    // 翻牌独立于图集的帧率。即使主画面不变，最后一次刷新也要画出稳定数字。
    counterTimer_.setTimerType(Qt::PreciseTimer);
    counterTimer_.setInterval(16);
    connect(&counterTimer_, &QTimer::timeout, this, [this] {
        if (!counter_.animating()) counterTimer_.stop();
        update();
    });
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(QStringLiteral("牌桌，方向键切换目标和道具，回车确认"));
    const auto dealer = manifest_["dealer"].toObject();
    dealerRect_ = rectOf(dealer["suggestedRect"]);
    const auto rects = manifest_["rects"].toObject();
    crt_ = rectOf(rects["crt"]);
    const auto boxes = rects["items"].toArray();
    table_ = loadImage(manifest_["scene"].toString());
    if (table_.size()!=canvas.size())
    {
        table_ = QImage(canvas.size(), QImage::Format_ARGB32);
        table_.fill(QColor("#0B211D"));
    }
    // 顺序与 ItemType 一致。固定四件沿用原片坐标，另外两件占近端空位。
    const std::array<QRect,itemTypeCount> areas{rectOf(boxes.at(1)),rectOf(boxes.at(2)),
        rectOf(boxes.at(3)),QRect(18,335,59,65),rectOf(boxes.at(0)),QRect(512,335,70,65)};
    const std::array<const char*,itemTypeCount> names{"magnifier","saw","beer","cigarette","handcuffs","inverter"};
    for (size_t i=0; i<itemTypeCount; ++i)
    {
        auto& icon = icons_[i];
        icon.rect = areas[i];
        const QImage src = loadImage(QStringLiteral("items/item_%1.png").arg(QString::fromLatin1(names[i])));
        icon.image = QImage(icon.rect.size(), QImage::Format_ARGB32);
        icon.image.fill(Qt::transparent);
        QPainter p(&icon.image);
        const auto pixels = fit(src, icon.rect.size()-QSize(10,10));
        p.drawImage(icon.image.rect().center()-pixels.rect().center(),pixels);
        p.end();
        icon.outline = outline(icon.image);
    }
    live_ = fit(loadImage("items/shell_live.png"), {26,58});
    blank_ = fit(loadImage("items/shell_blank.png"), {26,58});
    gun_ = loadImage("items/shotgun.png");

    // 仅在完整呼吸段的接点换动作；不使用旧的瞄准和开火剪辑。
    const auto clips = json(dealer["timing"].toString())["clips"].toObject();
    for (const char* name : {"breath","blink","breath","tilt_left","breath","glance",
                             "breath","grin","breath","blink","breath","tilt_right","breath","tap"})
    {
        auto clip = clips[name].toObject();
        idleOrder_ += intList(clip["order"]);
        idleTimes_ += intList(clip["durationMs"]);
    }
    common_ = std::make_shared<Load>();
    const auto crtPath = manifest_["gif"].toObject()["01_CRT.gif"].toObject()["path"].toString();
    QThreadPool::globalInstance()->start([job=common_, dealer, crtPath, rect=crt_] {
        job->gif(job->crt,crtPath,0,95,rect);
        job->pages(dealer["pages"].toArray(),{3220,2656});
        job->done = true;
    });
}

TableWidget::~TableWidget()
{
    cancel();
    common_->canceled = true;
}

void TableWidget::cancel()
{
    if (clip_) clip_->canceled = true;
    clip_.reset();
    loading_ = false;
}

void TableWidget::publishCounts(const State& state, bool newRound)
{
    displayedCounts_={state.liveCount,state.blankCount};
    counter_.commit(displayedCounts_,newRound);
    if (counter_.animating()) counterTimer_.start();
    else counterTimer_.stop();
    update();
}

void TableWidget::applyFeedback()
{
    if (applied_) return;
    applied_=true;
    // 使用啤酒的提示在前，退弹类型和余量要等掉落的第一帧才公开。
    if (cue_.action==Action::Item && cue_.item==ItemType::Beer) return;
    const tableui::Counts next{cue_.after.liveCount,cue_.after.blankCount};
    if (cue_.action==Action::Reload || !(next==displayedCounts_))
        publishCounts(cue_.after, cue_.action==Action::Reload);
}

void TableWidget::setState(State state)
{
    if (cue_.action==Action::Idle)
    {
        counter_.reset();
        publishCounts(state);
    }
    else applyFeedback();  // 跳过动画或跨过反馈帧时，仍按队列顺序提交一次。
    cancel();
    state_ = state;
    cue_ = {Action::Idle,{}};
    frame_ = -1;
    applied_ = false;
    advance(0);
}

void TableWidget::begin(Cue cue)
{
    cancel();
    focusChoice(-1);
    pressed_ = -1;
    cue_ = cue;
    applied_ = false;
    frame_ = -1;
    boot_ = 0;
    times_.clear();
    const auto action = cue.action;
    if (action==Action::Opening)
    {
        // 每轮都有独立的牌桌。新建、重开及读档续玩均使用本轮的真实初始快照。
        state_=cue.after;
        counter_.reset();
        publishCounts(state_,true);
        render();
    }
    if (action == Action::Item)
    {
        impact_=180;
        duration_=720;
        return;
    }
    loading_=true;
    clip_=std::make_shared<Load>();
    if (cue.isDrop())
    {
        impact_=0;
        duration_=dropFrames*dropFrameMs;
        const QString path=action==Action::DropLive ? "beer/drop_live.png" : "beer/drop_blank.png";
        QThreadPool::globalInstance()->start([job=clip_,path] {
            if (!job->canceled) job->images.append(loadImage(path));
            job->done=true;
        });
        return;
    }
    if (action==Action::Live || action==Action::Blank)
    {
        const QString key = state_.playerTurn
            ? (cue.targetPlayer ? "player_self" : "player_to_dealer")
            : (cue.targetPlayer ? "dealer_to_player" : "dealer_self");
        const auto spec = manifest_["actions"].toObject()[key].toObject();
        times_=intList(spec["durationMs"]);
        impact_=sum(times_,spec["impactFrame"].toInt());
        QThreadPool::globalInstance()->start([job=clip_,spec] {
            job->pages(spec["pages"].toArray(),{3072,2160});
            job->done=true;
        });
    }
    else
    {
        const bool opening = action==Action::Opening;
        const bool tray = opening || action==Action::Reload;
        const auto spec = manifest_["gif"].toObject()[tray ? "02_Opening.gif" : "03_Lens.gif"].toObject();
        auto range = spec["segments"].toObject()[action==Action::LensRed ? "red" : "grey"].toArray();
        const int first = opening ? 0 : tray ? 30 : range.at(0).toInt();
        const int last = opening ? 79 : tray ? 30 : range.at(1).toInt();
        times_=intList(spec["durationMs"]).mid(first,last-first+1);
        if (opening)
        {
            boot_ = sum(intList(manifest_["gif"].toObject()["01_CRT.gif"].toObject()["durationMs"]),13);
            impact_=boot_+sum(times_,22);
        }
        else if (tray)
        {
            // 重装仅短暂展示托盘，开场整段每轮只播放一次。
            times_={1550};
            impact_=0;
        }
        else impact_=sum(times_,23);
        QThreadPool::globalInstance()->start([job=clip_,spec,first,last] {
            job->gif(job->images,spec["path"].toString(),first,last);
            job->done=true;
        });
    }
    duration_=boot_+sum(times_,times_.size());
}

int TableWidget::itemEndMs() const
{
    if (cue_.action==Action::Item) return duration_;
    if (cue_.action==Action::LensRed || cue_.action==Action::LensGrey)
        return sum(times_, lensExit);
    return 0;
}

bool TableWidget::ready()
{
    if (!loading_) return true;
    if (!clip_->done || !common_->done) return false;
    loading_=false;
    if (cue_.isDrop())
    {
        if (clip_->images.isEmpty() || clip_->images.first().size()!=QSize(2048,1040))
        {
            clip_.reset();
            duration_=1000;  // 图集缺失时短暂显示真实弹种，随后继续队列。
        }
        return true;
    }
    const bool shot=cue_.action==Action::Live || cue_.action==Action::Blank;
    if (!clip_->ok || times_.isEmpty() || clip_->images.size()!=(shot ? 3 : times_.size())
        || (shot && times_.size()!=60))
    {
        qWarning() << "V10 unavailable segment:" << root + "manifest.json";
        duration_=impact_=0;
    }
    return true;
}

void TableWidget::updateDealer(int id)
{
    if (!common_->done || dealerFrame_==id) return;
    const auto f = TableFrames::dealer(id);
    if (f.page<0 || f.page>=common_->images.size()) return;
    // 原始格整张缩放，始终使用同一个桌沿锚点。
    dealer_ = common_->images.at(f.page).copy(f.source).scaled(dealerRect_.size(),
        Qt::IgnoreAspectRatio, Qt::FastTransformation);
    dealerOutline_=outline(dealer_);
    dealerFrame_=id;
}

void TableWidget::advance(int elapsed)
{
    const auto action=cue_.action;
    if (loading_) return;
    const int prev=frame_;
    const bool changed = !applied_ && elapsed>=impact_ && action!=Action::Idle;
    if (changed) applyFeedback();
    if (action==Action::Idle || action==Action::Item || cue_.isDrop())
    {
        int period=sum(idleTimes_,idleTimes_.size());
        int i=period>0 ? TableFrames::indexAt(idleTimes_,elapsed%period) : 0;
        const int dealerId=idleOrder_.value(i);
        frame_=cue_.isDrop() ? elapsed/dropFrameMs : dealerId;
        if (frame_==prev && !changed && (dealerFrame_==dealerId || !common_->done)) return;
        updateDealer(dealerId);
    }
    else
    {
        if (elapsed<boot_)
        {
            frame_=-2-TableFrames::indexAt(intList(manifest_["gif"].toObject()["01_CRT.gif"].toObject()["durationMs"]),elapsed);
            updateDealer(0);
        }
        else frame_=TableFrames::indexAt(times_,elapsed-boot_);
        if (frame_<0 && elapsed>=boot_) return;
        if (frame_==prev && !changed) return;
    }
    render();
    if (interactive() && underMouse() && !keyboard_) focusChoice(hitTest(mapFromGlobal(QCursor::pos())));
    update();
}

void TableWidget::drawIdle(QPainter& p)
{
    if (!dealer_.isNull()) p.drawImage(dealerRect_.topLeft(),dealer_);
    else if (common_->done) p.drawText(dealerRect_,Qt::AlignCenter,QStringLiteral("荷官"));
    if (cue_.action!=Action::Opening) p.drawImage(QRect(270,171,257,257),gun_);
    const auto& state=applied_ ? cue_.after : state_;
    for (size_t i=0; i<itemTypeCount; ++i)
        if (state.inventory[i]>0) p.drawImage(icons_[i].rect.topLeft(),icons_[i].image);
    if (cue_.action==Action::Item)
    {
        int index=static_cast<int>(cue_.item);
        p.drawImage(QPoint(358,249),icons_[index].image);
        p.setPen(gold);
        p.drawText(QRect(243,315,300,32),Qt::AlignCenter,
            (state_.playerTurn ? QStringLiteral("玩家使用") : QStringLiteral("荷官使用")) +
            QString::fromUtf8(itemCatalog()[index]->name()));
    }
}

void TableWidget::render()
{
    const Action action=cue_.action;
    bool shot=action==Action::Live || action==Action::Blank;
    const State& shown=applied_ ? cue_.after : state_;
    if (!clip_ || frame_<0 || cue_.isDrop())
    {
        scene_=table_.copy();
        QPainter p(&scene_);
        drawIdle(p);
        if (cue_.isDrop() && frame_>=0 && frame_<dropFrames)
        {
            // 透明帧自带下落、弹跳、阴影和文字；只叠加当前格，避免拖影。
            if (clip_)
            {
                p.setRenderHint(QPainter::SmoothPixmapTransform,false);
                const QRect src((frame_%8)*256,(frame_/8)*208,256,208);
                p.drawImage(QRect(288,200,256,208),clip_->images.first(),src);
            }
            else
            {
                const bool live=action==Action::DropLive;
                p.setPen(live ? QColor("#FF8274") : QColor("#AFBFBE"));
                p.drawText(QRect(288,344,256,48),Qt::AlignCenter,
                           live ? QStringLiteral("实弹") : QStringLiteral("空包弹"));
            }
        }
        p.end();
        drawScreen(scene_,shown);
    }
    else
    {
        int source=frame_;
        // 空包弹只显示前段和安全的恢复段，保持原片时间轴，跳过闪光、红屏与受击姿势。
        if (action==Action::Blank)
        {
            const int last=cue_.targetPlayer ? 36 : 45;
            const int before=!state_.playerTurn && cue_.targetPlayer ? 30 : 29;
            if (source>before && source<last) source=before;
        }
        QImage reference;
        if (shot)
        {
            const auto f=TableFrames::action(source);
            scene_=clip_->images.at(f.page).copy(f.source);
            reference=clip_->images.first();
        }
        else
        {
            scene_=clip_->images.at(source).copy();
            reference=clip_->images.first();
        }
        // 整幅动作帧已经包含布景和演员。只修复库存与托盘，不能叠加待机人物。
        const bool lens=action==Action::LensRed || action==Action::LensGrey;
        // CRT 和库存都必须从未修复的桌面取光照；空库存时不可用修复后的桌布估算。
        drawScreen(scene_,shown);
        repairItems(scene_,reference,lens ? cue_.after : shown);
        if (action==Action::Opening || action==Action::Reload)
            drawTray(scene_, action==Action::Reload ? 30 : source, shown);
    }
    if (action==Action::Blank && applied_ && frame_<40)
    {
        QPainter p(&scene_);
        p.fillRect(580,66,120,32,QColor(3,12,13,215));
        p.setPen(gold);
        p.drawText(QRect(580,66,120,32),Qt::AlignCenter,QStringLiteral("咔哒"));
    }
}

// 由原片左侧静止区域估计这一帧的亮度和偏色。手、袖子和镜片与静态参照
// 不相符，保留原片像素。只对实际缺失的示例道具或新增库存做修补。
namespace
{
struct Light
{
    double gain=1, r=0, g=0, b=0;
    Light(const QImage& frame, const QImage& ref)
    {
        double src[3]{}, dst[3]{}, square=0, product=0;
        int n=0;
        for (int y=338; y<398; y+=2)
            for (int x=28; x<163; x+=2)
            {
                QRgb a=ref.pixel(x,y), b=frame.pixel(x,y);
                for (int i=0; i<3; ++i)
                {
                    int u=(a>>(8*i))&255, v=(b>>(8*i))&255;
                    src[i]+=u; dst[i]+=v; square+=u*u; product+=u*v;
                }
                ++n;
            }
        for (int i=0;i<3;++i)
        {
            square-=src[i]*src[i]/n;
            product-=src[i]*dst[i]/n;
        }
        gain=qBound(0.0, product/qMax(1.0,square), 1.1);
        r=(dst[2]-gain*src[2])/n; g=(dst[1]-gain*src[1])/n; b=(dst[0]-gain*src[0])/n;
    }
    QRgb operator()(QRgb c) const
    {
        return qRgb(qBound(0,qRound(gain*qRed(c)+r),255),qBound(0,qRound(gain*qGreen(c)+g),255),
                    qBound(0,qRound(gain*qBlue(c)+b),255));
    }
};

int distanceRGB(QRgb a,QRgb b)
{
    return qMax(qAbs(qRed(a)-qRed(b)),qMax(qAbs(qGreen(a)-qGreen(b)),qAbs(qBlue(a)-qBlue(b))));
}
}

void TableWidget::repairItems(QImage& image, const QImage& ref, const State& shown) const
{
    const Light light(image,ref);
    const int tolerance=light.gain<0.95 ? 38 : 15;
    for (size_t i=0;i<itemTypeCount;++i)
    {
        const auto& slot=icons_[i];
        const bool baked = i!=size_t(ItemType::Inverter) && i!=size_t(ItemType::Cigarette);
        if (baked==(shown.inventory[i]>0)) continue;
        for (int y=slot.rect.top();y<=slot.rect.bottom();++y)
        {
            auto* line=reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x=slot.rect.left();x<=slot.rect.right();++x)
            {
                const QRgb original=ref.pixel(x,y);
                const QRgb pixel=baked ? table_.pixel(x,y) : slot.image.pixel(x-slot.rect.x(),y-slot.rect.y());
                if (qAlpha(pixel)<80 || (baked && distanceRGB(original,pixel)<10)) continue;
                if (distanceRGB(line[x],light(original))<=tolerance) line[x]=light(pixel);
            }
        }
    }
}

void TableWidget::drawTray(QImage& image, int index, const State& shown) const
{
    if (index<13 || index>58 || (shown.liveCount==3 && shown.blankCount==3)) return;
    // V10 动态托盘内衬的逐帧边界。首尾两帧只露出一部分，不能盖住前景手指。
    static const QRect entering[]={
        {335,224,120,47},{313,224,164,54},{294,224,202,62},{289,230,212,64},
        {283,237,224,64},{278,244,234,64},{273,250,244,64},{270,255,250,64},{268,258,254,64}};
    static const QRect leaving[]={
        {269,257,252,64},{272,253,246,64},{276,247,238,64},{281,240,228,64},
        {287,232,216,64},{294,225,202,62},{311,224,168,55},{334,224,122,47}};
    const QRect tray=index<22 ? entering[index-13] : index>50 ? leaving[index-51] : QRect(267,259,256,64);
    const int count=shown.liveCount+shown.blankCount;
    QPainter p(&image);
    p.setClipRect(tray);
    p.fillRect(tray,image.pixelColor(395,tray.center().y()));
    if (!count) return;
    const int h=qMin(48,tray.height()-6);
    const int spacing=qMin(40,(tray.width()-8)/count);
    for (int i=0;i<count;++i)
    {
        int x=395+(2*i-count+1)*spacing/2;
        const auto& icon=i<shown.liveCount ? live_ : blank_;
        p.drawImage(QRect(x-h*13/58,tray.center().y()-h/2,h*26/58,h),icon);
    }
}

void TableWidget::drawScreen(QImage& image, const State& shown) const
{
    if (crt_.isEmpty() || (cue_.action==Action::Opening && frame_==-1)) return;
    const bool hasCrt=common_->done && common_->crt.size()==96;
    if (frame_<-1 && hasCrt)
    {
        QPainter p(&image);
        p.drawImage(crt_.topLeft(),common_->crt.at(-frame_-2));
        return;
    }
    // 从开机后稳定帧取扫描线和字样，抹去预设生命格后按实际最大生命重排。
    QImage screen=hasCrt ? common_->crt.at(18).copy() : QImage(crt_.size(),QImage::Format_ARGB32);
    if (!hasCrt) screen.fill(QColor("#042921"));
    QPainter p(&screen);
    QFont font=p.font();font.setPixelSize(12);p.setFont(font);
    for (int row=0;row<2;++row)
    {
        const bool player=row==1;
        const QColor color=player ? QColor("#83FFD1") : gold;
        int y=9+row*30;
        p.fillRect(39,y-3,52,20,QColor("#06231D"));
        p.fillRect(0,y-2,8,20,QColor("#072820"));
        if (!hasCrt)
        {
            p.setPen(color);
            p.drawText(9,y+11,player ? QStringLiteral("玩家") : QStringLiteral("荷官"));
        }
        if (shown.active && shown.playerTurn==player) p.fillRect(2,y+1,4,12,color);
        int health=player ? shown.playerHealth : shown.dealerHealth;
        for (int i=0; i<maxHealth_; ++i)
        {
            int x=41+46*i/maxHealth_, w=46/maxHealth_-2;
            p.fillRect(x,y,w,14,QColor("#416857"));
            p.fillRect(x+1,y+1,w-2,12,i<health ? color : QColor("#020D0C"));
        }
    }
    for (int y=0;y<screen.height();y+=3) p.fillRect(0,y,91,1,QColor(0,0,0,42));
    p.end();
    // CRT 干扰只借用原 GIF 的扫描条，禁止将示例扣血画到屏幕。
    if (hasCrt && cue_.action==Action::Live && applied_)
    {
        int offset=frame_-(state_.playerTurn || !cue_.targetPlayer ? 30 : 31);
        if (offset>=0 && offset<5)
        {
            const QImage& noise=common_->crt.at((cue_.targetPlayer ? 75 : 44)+offset);
            for (int y=0;y<screen.height();++y)
                for (int x=0;x<screen.width();++x)
                    if (qGreen(noise.pixel(x,y))>90 && (y<6 || (y>24 && y<36) || y>54))
                        screen.setPixel(x,y,noise.pixel(x,y));
        }
    }
    // 退弹图集只有局部透明像素，不能拿它估算整张桌面和 CRT 的光照。
    if (clip_ && frame_>=0 && !cue_.isDrop())
    {
        const Light light(image,clip_->images.first());
        for (int y=0;y<screen.height();++y)
            for (int x=0;x<screen.width();++x)
                screen.setPixel(x,y,light(screen.pixel(x,y)));
    }
    QPainter painter(&image);
    painter.drawImage(crt_.topLeft(),screen);
}

bool TableWidget::interactive() const
{
    return cue_.action==Action::Idle && state_.active && state_.playerTurn;
}

QRect TableWidget::viewport() const
{
    const QSize s=canvas.size().scaled(size(),Qt::KeepAspectRatio);
    return {(width()-s.width())/2,(height()-s.height())/2,s.width(),s.height()};
}

int TableWidget::hitTest(QPoint pos) const
{
    const QRect view=viewport();
    if (!interactive() || !view.contains(pos)) return -1;
    QPoint pt((pos.x()-view.x())*768/view.width(),(pos.y()-view.y())*432/view.height());
    if (selfMark.contains(pt)) return Self;
    if (TableFrames::hit(dealer_,dealerRect_,pt)) return Dealer;
    for (size_t i=0;i<itemTypeCount;++i)
        if (state_.inventory[i]>0 && TableFrames::hit(icons_[i].image,icons_[i].rect,pt)) return int(i);
    return -1;
}

void TableWidget::focusChoice(int id)
{
    if (choice_==id) return;
    choice_=id;
    setCursor(id<0 ? Qt::ArrowCursor : Qt::PointingHandCursor);
    update();
}

void TableWidget::activate(int id)
{
    if (!interactive()) return;
    if ((id==Dealer || id==Self) && chooseTarget) chooseTarget(id==Self);
    else if (id>=0 && id<Dealer && state_.inventory[id]>0 && chooseItem)
        chooseItem(static_cast<ItemType>(id));
}

void TableWidget::mouseMoveEvent(QMouseEvent* e)
{
    keyboard_=false;
    focusChoice(hitTest(e->pos()));
}
void TableWidget::mousePressEvent(QMouseEvent* e)
{
    if (e->button()!=Qt::LeftButton) return;
    keyboard_=false;
    pressed_=hitTest(e->pos());
    focusChoice(pressed_);
}
void TableWidget::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button()!=Qt::LeftButton) return;
    const int id=pressed_;
    pressed_=-1;
    if (id>=0 && hitTest(e->pos())==id) activate(id);
}
void TableWidget::leaveEvent(QEvent*)
{
    if (!keyboard_) focusChoice(-1);
}
void TableWidget::focusOutEvent(QFocusEvent*)
{
    pressed_=-1;
    focusChoice(-1);
}
void TableWidget::focusInEvent(QFocusEvent* e)
{
    if (interactive() && (e->reason()==Qt::TabFocusReason || e->reason()==Qt::BacktabFocusReason))
    {
        keyboard_=true;
        focusChoice(e->reason()==Qt::TabFocusReason ? Dealer : Self);
    }
}

bool TableWidget::cycle(int step)
{
    QList<int> choices{Dealer,Self};
    for (int i : {3,4,0,5,1,2})
        if (state_.inventory[i]>0) choices.append(i);
    int i=choice_<0 ? (step>0 ? 0 : int(choices.size())-1) : choices.indexOf(choice_)+step;
    if (i<0 || i>=choices.size()) return false;
    keyboard_=true;
    focusChoice(choices[i]);
    return true;
}
bool TableWidget::focusNextPrevChild(bool next)
{
    if (interactive() && cycle(next ? 1 : -1)) return true;
    return QWidget::focusNextPrevChild(next);
}
void TableWidget::keyPressEvent(QKeyEvent* e)
{
    if (e->isAutoRepeat()) return;
    if (interactive())
    {
        switch(e->key())
        {
        case Qt::Key_Up: case Qt::Key_Left: if (!cycle(-1)) {focusChoice(-1);cycle(-1);} return;
        case Qt::Key_Down: case Qt::Key_Right: if (!cycle(1)) {focusChoice(-1);cycle(1);} return;
        case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space: activate(choice_); return;
        }
    }
    QWidget::keyPressEvent(e);
}

void TableWidget::drawInteraction(QPainter& p)
{
    if (cue_.action!=Action::Idle || !state_.active) return;
    QFont f=font();f.setPixelSize(15);f.setBold(true);p.setFont(f);
    QString label=state_.playerTurn ? QStringLiteral("玩家回合") : QStringLiteral("荷官思考中…");
    if (interactive())
    {
        if (choice_==Dealer)
        {
            p.drawImage(dealerRect_.topLeft()-QPoint(2,2),dealerOutline_);
            label=QStringLiteral("选择荷官");
        }
        if (choice_>=0 && choice_<Dealer)
        {
            const auto& icon=icons_[choice_];
            p.drawImage(icon.rect.topLeft()-QPoint(2,2),icon.outline);
            label=QStringLiteral("使用%1").arg(QString::fromUtf8(itemCatalog()[choice_]->name()));
        }
        const bool selected=choice_==Self;
        if (selected) label=QStringLiteral("选择自己");
        p.setPen(QPen(selected ? gold : QColor("#917447"),selected ? 2 : 1));
        p.setBrush(selected ? QColor("#543A19") : QColor(4,21,18,220));
        p.drawRect(selfMark);
        p.setPen(gold);
        p.drawText(selfMark,Qt::AlignCenter,QStringLiteral("▼  自己"));
    }
    const QRect badge=rectOf(manifest_["rects"].toObject()["badge"]);
    p.fillRect(badge,QColor("#050F10"));
    p.setPen(gold);
    p.drawText(badge,Qt::AlignCenter,label);
}

void TableWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(),QColor("#050E0D"));
    p.setRenderHint(QPainter::SmoothPixmapTransform,false);
    const QRect view=viewport();
    p.drawImage(view,scene_.isNull() ? table_ : scene_);
    p.setViewport(view);
    p.setWindow(canvas);
    drawInteraction(p);
    // 在所有整场动画与局部叠层之后统一绘制，不从已经预结算的 Game 读取未来状态。
    counter_.paint(p,displayedCounts_);
    // 等当前动作真正画到牌桌上再通知音频。解码等待、待机和跳过的帧都不触发。
    if (framePresented && !loading_ && frame_>=0 && cue_.action!=Action::Idle)
        framePresented(cue_, frame_, applied_);
}
