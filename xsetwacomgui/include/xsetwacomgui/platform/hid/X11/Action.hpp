#pragma once

#include <cstdint>

enum class Action : uint8_t
{
    LEFT_BUTTON = 1,
    MIDDLE_BUTTON,
    RIGHT_BUTTON,
    SCROLL_UP,
    SCROLL_DOWN,
    SCROLL_LEFT,
    SCROLL_RIGHT,
    BACKWARD_BUTTON,
    FORWARD_BUTTON
};
