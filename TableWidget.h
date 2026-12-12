#pragma once

#include <QWidget>

class TableWidget : public QWidget
{
public:
    struct State
    {
        int playerHealth;
        int dealerHealth;
        int liveCount;
        int blankCount;
        bool playerTurn;
        bool active;
    };

    explicit TableWidget(int maxHealth, QWidget* parent = nullptr);
    void setState(State state);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    int maxHealth_;
    State state_{};
};
