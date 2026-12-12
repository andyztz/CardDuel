#include "Participant.h"
#include<iostream>
using namespace std;


Participant::Participant(int initialHealth):health_(initialHealth), maxHealth_(initialHealth)
{}

int Participant::health() const
{
    return health_;
}

void Participant::takeDamage(int damage)
{
    if(damage<0)
    {
        return;
    }
    else
    {
        health_-=damage;
        if(health_<0)
        {
            health_=0;
        }
    }
}

//实现啤酒的功能  因为啤酒的使用对象是恢复对应participant的生命值,所以我们在这个participant.cpp里面实现
bool Participant::restoreOneHealth()
{
    if (health_ <= 0 || health_ >= maxHealth_)
    {
        return false;
    }
    ++health_;
    return true;
}
