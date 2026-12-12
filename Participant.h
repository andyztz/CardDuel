#pragma once

class Participant
{
public:
    explicit Participant(int initialHealth);

    int health() const;
    void takeDamage(int damage);
    bool restoreOneHealth();

private:
    int health_;
    int maxHealth_;
};