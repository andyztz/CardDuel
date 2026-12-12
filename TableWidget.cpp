#include "TableWidget.h"

#include <QPainter>

TableWidget::TableWidget(int maxHealth, QWidget* parent)
    : QWidget(parent), maxHealth_(maxHealth)
{
    setMinimumSize(320, 148);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

//负责保存当前牌桌新的状态,然后调用update()函数实现牌桌重绘
void TableWidget::setState(State state)
{
    state_ = state;
    update();  // 请求 Qt 重绘牌桌。
}
/*
拿玩家从 3 点生命掉到 2 点举例：
1. Game 结算扣血，GameWindow::refresh() 把最新的 playerHealth = 2 传给牌桌。
2. setState() 先用 state_ = state; 保存新数据，再调用 update() 请求重绘。
3. Qt 随后调用 paintEvent()。你在里面用 QPainter 读取新的 state_.playerHealth，把前两格画亮，第三格画暗。
setState() 保存新数据
    → update() 请求重绘
    → Qt 的事件循环处理请求
    → paintEvent() 按新数据画出牌桌
真正决定画什么的是 paintEvent()。 update() 返回时，绘制可能还没发生。如果短时间内连续调用了几次 update()，Qt 可以把请求合并，之后按最新的 state_ 画一次。(意思是:我们的这个`paintEvent()`的这个函数是根据我们的state_的数据办事的,连续两次更新这个生命值,最终给到的这个`paintEvent()`的是最新的 1 点生命,画面就直接画出 1/3)
*/

void TableWidget::paintEvent(QPaintEvent*)
{
    //先指定画在哪个控件上
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#163A34"));
    painter.drawRoundedRect(rect(), 14, 14);

    // 高亮边框标出当前行动方。
    //用同一个 lambda 画玩家和荷官
    const auto drawSide = [&](const QRectF& panel, const QString& name,
                              int health, bool highlighted) {
        painter.setPen(QPen(QColor(highlighted ? "#F5CF82" : "#52716A"),
                            highlighted ? 2 : 1));
        painter.setBrush(QColor("#102D29"));
        painter.drawRoundedRect(panel, 8, 8);

        painter.setPen(QColor("#F5F1E6"));
        painter.drawText(QRectF(panel.x(), panel.y() + 6, panel.width(), 26),
                         Qt::AlignCenter, name);

        constexpr int cell = 14;
        constexpr int gap = 6;
        const int rowWidth = maxHealth_ * (cell + gap) - gap;
        const qreal start = panel.center().x() - rowWidth / 2.0;
        painter.setPen(Qt::NoPen);
        //用循环画生命格
        for (int i = 0; i < maxHealth_; ++i)
        {
            painter.setBrush(QColor(i < health ? "#81D8AF" : "#42635B"));
            painter.drawRoundedRect(
                QRectF(start + i * (cell + gap), panel.y() + 37, cell, cell),
                3, 3);
        }
    };

    const qreal panelWidth = (width() - 36) / 2.0;
    drawSide(QRectF(12, 12, panelWidth, 64),
             QStringLiteral("玩家 · %1/%2").arg(state_.playerHealth).arg(maxHealth_),
             state_.playerHealth, state_.active && state_.playerTurn);
    drawSide(QRectF(24 + panelWidth, 12, panelWidth, 64),
             QStringLiteral("荷官 · %1/%2").arg(state_.dealerHealth).arg(maxHealth_),
             state_.dealerHealth, state_.active && !state_.playerTurn);

    const QString turn = !state_.active ? QStringLiteral("本轮结束")
        : state_.playerTurn ? QStringLiteral("玩家回合") : QStringLiteral("荷官回合");
    painter.setPen(QColor("#F5CF82"));
    painter.drawText(QRect(0, 84, width(), 24), Qt::AlignCenter, turn);
    painter.setPen(QColor("#F5F1E6"));
    painter.drawText(QRect(0, 110, width(), 24), Qt::AlignCenter,
                     QStringLiteral("剩余实弹 %1     空包弹 %2")
                         .arg(state_.liveCount).arg(state_.blankCount));
}

/*
我们将原来的上面的,显示一行状态文字的位置，换成牌桌这个对象
然后我们现在对这个牌桌对象进行绘制:按顺序画四层：
先画底色，再画两个角色面板，再画生命格和名字，最后画回合与弹药文字。 每个图形画在哪里，由你传给 QPainter 的坐标决定
1. 先指定画在哪个控件上
2. 用同一个 lambda 画玩家和荷官
3. 用循环画生命格
*/
