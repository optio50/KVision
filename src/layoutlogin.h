#ifndef LAYOUTLOGIN_H
#define LAYOUTLOGIN_H

// One login is tried before the other cameras on that recorder open.
// A refusal blocks them. A timeout does not. A camera with no login is not held.

enum class LayoutProbe {
    None = 0,
    Running = 1,
    Opened = 2,
    Blocked = 3
};

enum class LayoutLoginChoice {
    Open = 0,
    Wait = 1,
    Block = 2
};

inline LayoutLoginChoice layoutLoginChoice(bool needsLogin, bool alreadyRefused, bool alreadyLogged, LayoutProbe probe)
{
    if (!needsLogin)
        return LayoutLoginChoice::Open;
    if (alreadyRefused)
        return LayoutLoginChoice::Block;
    if (alreadyLogged)
        return LayoutLoginChoice::Open;
    if (probe == LayoutProbe::Opened)
        return LayoutLoginChoice::Open;
    if (probe == LayoutProbe::Blocked)
        return LayoutLoginChoice::Block;
    return LayoutLoginChoice::Wait;
}

#endif
