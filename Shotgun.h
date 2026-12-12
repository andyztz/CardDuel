#pragma once

#include <deque>
#include <optional>
using namespace std;

enum class Shell
{
    Live,
    Blank
};

class Shotgun
{
public:
    void load(deque<Shell> shells);
    bool empty() const;
    Shell takeNext();
    optional<Shell> peekNext() const;
    int count(Shell type) const;
    bool invertNext();

private:
    deque<Shell> shells_;
};
