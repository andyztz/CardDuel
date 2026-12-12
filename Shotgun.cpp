#include<iostream>
using namespace std;
#include "Shotgun.h"


void Shotgun::load(deque<Shell> shells)
{
    shells_=shells;
}

bool Shotgun::empty() const
{
    return shells_.empty();
}

Shell Shotgun::takeNext()
{
    Shell temp;
    temp=shells_.front();
    shells_.pop_front();
    return temp;
}


optional<Shell> Shotgun::peekNext() const
{
    if (empty())
    {
        return nullopt;
    }

    return shells_.front();
}

int Shotgun::count(Shell type) const
{
    int total = 0;
    for (Shell shell : shells_)
    {
        if (shell == type)
        {
            ++total;
        }
    }
    return total;
}


//实现逆转器(逆转器的使用对象就是这个枪,所以在这个shotgun.cpp里面实现)
bool Shotgun::invertNext()
{
    if (empty())
    {
        return false;
    }
    Shell& next = shells_.front();
    next = next == Shell::Live ? Shell::Blank : Shell::Live;
    return true;
}
