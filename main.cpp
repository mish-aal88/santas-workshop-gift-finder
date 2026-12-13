#include "raylib.h"
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstring>

#if defined(PLATFORM_WEB)
    #include <emscripten/emscripten.h>
#endif

// -----------------------------------------------------------------------------
// Data Structures & State
// -----------------------------------------------------------------------------
enum AppState {
    STATE_INPUT,
    STATE_THINKING,
    STATE_DEBATE,
    STATE_VERDICT
};

struct Snowflake {
    Vector2 pos;
    float speed;
    float radius;
    float drift;
};

struct WorkshopResult {
    std::string gift1;
    std::string gift2;
    std::string gift3;
    std::string practicalLine;
    std::string sentimentalLine;
    std::string chaoticLine;
    std::string santaPick;
    std::string santaReason;
    bool ready = false;
    bool error = false;
};
