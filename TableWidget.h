#pragma once
#include "Item.h"
#include "FlipCounter/QtCounter.h"
#include <QImage>
#include <QJsonObject>
#include <QTimer>
#include <QWidget>
#include <array>
#include <functional>
#include <memory>

class TableWidget : public QWidget
{
public:
    struct State
    {
        int playerHealth, dealerHealth, liveCount, blankCount;
        bool playerTurn, active;
        std::array<int, itemTypeCount> inventory{};
    };
    enum class Action { Idle, Opening, Item, LensRed, LensGrey, Live, Blank, Reload, DropLive, DropBlank };
    struct Cue
    {
        Action action;
        State after;
        ItemType item = ItemType::Count;
        bool targetPlayer = false;
        bool isDrop() const { return action==Action::DropLive || action==Action::DropBlank; }
    };

    explicit TableWidget(int maxHealth, QWidget* parent = nullptr);
    ~TableWidget() override;
    void setState(State state);
    void begin(Cue cue);
    bool ready();
    void advance(int elapsed);
    void cancel();
    int duration() const { return duration_; }
    int impact() const { return impact_; }
    static constexpr int lensEnter = 9, lensExit = 56;
    int itemEndMs() const;
    std::function<void(bool)> chooseTarget;
    std::function<void(ItemType)> chooseItem;
    std::function<void(const Cue&, int, bool)> framePresented;

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void focusOutEvent(QFocusEvent*) override;
    void focusInEvent(QFocusEvent*) override;
    bool focusNextPrevChild(bool next) override;

private:
    struct Load;
    struct Icon { QRect rect; QImage image, outline; };
    static constexpr int Dealer = int(itemTypeCount), Self = Dealer + 1;
    bool interactive() const;
    int hitTest(QPoint pos) const;
    void focusChoice(int id);
    void activate(int id);
    bool cycle(int step);
    QRect viewport() const;
    void drawIdle(QPainter& p);
    void drawScreen(QImage& image, const State& shown) const;
    void repairItems(QImage& image, const QImage& reference, const State& shown) const;
    void drawTray(QImage& image, int frame, const State& shown) const;
    void drawInteraction(QPainter& p);
    void updateDealer(int id);
    void render();
    void publishCounts(const State& state, bool newRound = false);
    void applyFeedback();

    int maxHealth_;
    tableui::QtCounter counter_;
    tableui::Counts displayedCounts_{};  // 只记录已公开的快照，不参与游戏计数。
    QTimer counterTimer_;
    State state_{};
    Cue cue_{Action::Idle, {}};
    QJsonObject manifest_;
    QImage table_, scene_, dealer_, dealerOutline_, gun_, live_, blank_;
    std::array<Icon,itemTypeCount> icons_;
    QRect crt_, dealerRect_;
    QVector<int> idleOrder_, idleTimes_, times_;
    std::shared_ptr<Load> common_, clip_;
    int frame_ = -1, dealerFrame_ = -1, duration_ = 0, impact_ = 0, boot_ = 0;
    int choice_ = -1, pressed_ = -1;
    bool keyboard_ = false, loading_ = false, applied_ = false;
};
