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

// Global state for Emscripten callback access
static AppState g_state = STATE_INPUT;
static WorkshopResult g_result;
static std::string g_apiKey = "";
static std::string g_interests = "mechanical keyboards, astronomy, espresso";
static std::string g_budget = "$75";
static int g_activeInput = 0; // 0 = Interests, 1 = Budget, 2 = API Key

// Animation & Debate timers
static float g_time = 0.0f;
static int g_debateStage = 0; // 0: Gifts reveal, 1: Practical, 2: Sentimental, 3: Chaotic, 4: Santa
static float g_typewriterChars = 0.0f;
static float g_shakeTimer = 0.0f;
static std::vector<Snowflake> g_snow;

// -----------------------------------------------------------------------------
// Helper: Extract Delimited Tags from AI Response
// -----------------------------------------------------------------------------
std::string ExtractTag(const std::string& text, const std::string& tag) {
    std::string openTag = "[" + tag + "]";
    std::string closeTag = "[/" + tag + "]";
    size_t start = text.find(openTag);
    if (start == std::string::npos) return "A mysterious North Pole prototype!";
    start += openTag.length();
    size_t end = text.find(closeTag, start);
    if (end == std::string::npos) return text.substr(start);
    
    std::string extracted = text.substr(start, end - start);
    // Trim leading/trailing whitespace
    size_t first = extracted.find_first_not_of(" \n\r\t");
    size_t last = extracted.find_last_not_of(" \n\r\t");
    if (first == std::string::npos) return "";
    return extracted.substr(first, (last - first + 1));
}

// -----------------------------------------------------------------------------
// C++ Callback Exposed to JavaScript Fetch
// -----------------------------------------------------------------------------
extern "C" {
#if defined(PLATFORM_WEB)
    EMSCRIPTEN_KEEPALIVE
#endif
    void OnGeminiResponse(const char* rawText, int isError) {
        if (isError || !rawText) {
            g_result.error = true;
            g_result.santaReason = "The North Pole carrier pigeon got lost in a blizzard! Check your API key.";
            g_state = STATE_INPUT;
            return;
        }
        std::string resp(rawText);
        g_result.gift1 = ExtractTag(resp, "GIFT1");
        g_result.gift2 = ExtractTag(resp, "GIFT2");
        g_result.gift3 = ExtractTag(resp, "GIFT3");
        g_result.practicalLine = ExtractTag(resp, "PRACTICAL");
        g_result.sentimentalLine = ExtractTag(resp, "SENTIMENTAL");
        g_result.chaoticLine = ExtractTag(resp, "CHAOTIC");
        g_result.santaPick = ExtractTag(resp, "PICK");
        g_result.santaReason = ExtractTag(resp, "REASON");
        
        g_result.ready = true;
        g_result.error = false;
        g_debateStage = 0;
        g_typewriterChars = 0.0f;
        g_state = STATE_DEBATE;
    }
}

// -----------------------------------------------------------------------------
// Trigger Gemini API via Browser Fetch (Web) or Fallback Mock (Desktop Test)
// -----------------------------------------------------------------------------
void AskSantasWorkshop(const std::string& interests, const std::string& budget, const std::string& apiKey) {
    g_state = STATE_THINKING;
    g_result.error = false;

    std::string prompt = 
        "You are running Santa's Workshop Gift Finder. "
        "Recipient interests: " + interests + ". Budget: " + budget + ". "
        "Suggest 3 specific gift ideas fitting both interests and budget. "
        "Then write a short, punchy 1-2 sentence debate line for each elf: "
        "1) Practical Elf (obsessed with utility, durability, budget efficiency), "
        "2) Sentimental Elf (obsessed with nostalgia, tears of joy, heartwarming memories), "
        "3) Chaotic Elf (unhinged, suggests slight modifications, explosions, or weird combos). "
        "Finally, declare Santa's final pick from the 3 and a 1-sentence jolly reason. "
        "Respond strictly using these exact tags with no markdown:\n"
        "[GIFT1]gift 1 name and price[/GIFT1]\n"
        "[GIFT2]gift 2 name and price[/GIFT2]\n"
        "[GIFT3]gift 3 name and price[/GIFT3]\n"
        "[PRACTICAL]Practical elf line[/PRACTICAL]\n"
        "[SENTIMENTAL]Sentimental elf line[/SENTIMENTAL]\n"
        "[CHAOTIC]Chaotic elf line[/CHAOTIC]\n"
        "[PICK]Winning gift name[/PICK]\n"
        "[REASON]Santa's short reason[/REASON]";

#if defined(PLATFORM_WEB)
    EM_ASM({
        const apiKey = UTF8ToString($0);
        const promptText = UTF8ToString($1);
        
        if (!apiKey || apiKey.trim() === "") {
            // Built-in Demo Mode if user leaves API key blank!
            setTimeout(() => {
                const demo = 
                    "[GIFT1]Custom Brass Espresso Tamper & Star Map ($65)[/GIFT1]" +
                    "[GIFT2]Tactile Switch Tester & Desk Nebula Lamp ($55)[/GIFT2]" +
                    "[GIFT3]Pocket Refractor Telescope & Thermos ($72)[/GIFT3]" +
                    "[PRACTICAL]The switch tester and nebula lamp leave $20 in the budget for batteries and require zero maintenance![/PRACTICAL]" +
                    "[SENTIMENTAL]Imagine them sipping warm espresso under a glowing star map on Christmas morning—pure magic![/SENTIMENTAL]" +
                    "[CHAOTIC]Strap the telescope to the espresso machine so they can shoot steamed milk into low-Earth orbit![/CHAOTIC]" +
                    "[PICK]Custom Brass Espresso Tamper & Star Map ($65)[/PICK]" +
                    "[REASON]Ho ho ho! It warms both the hands and the heart while staying neatly under budget![/REASON]";
                Module.ccall('OnGeminiResponse', null, ['string', 'number'], [demo, 0]);
            }, 1200);
            return;
        }

        const url = "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash:generateContent?key=" + encodeURIComponent(apiKey);
        fetch(url, {
            method: "POST",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify({
                contents: [{ parts: [{ text: promptText }] }]
            })
        })
        .then(res => res.json())
        .then(data => {
            if (data.candidates && data.candidates[0] && data.candidates[0].content) {
                const reply = data.candidates[0].content.parts[0].text;
                Module.ccall('OnGeminiResponse', null, ['string', 'number'], [reply, 0]);
            } else {
                Module.ccall('OnGeminiResponse', null, ['string', 'number'], ["", 1]);
            }
        })
        .catch(err => {
            Module.ccall('OnGeminiResponse', null, ['string', 'number'], ["", 1]);
        });
    }, apiKey.c_str(), prompt.c_str());
#else
    // Native desktop fallback for instant local testing
    std::string localMock = 
        "[GIFT1]Custom Brass Espresso Tamper ($65)[/GIFT1]"
        "[GIFT2]Tactile Keycap Set & Nebula Lamp ($55)[/GIFT2]"
        "[GIFT3]Travel Refractor Telescope ($72)[/GIFT3]"
        "[PRACTICAL]High utility, zero recurring costs, and fits right on a desk without clutter.[/PRACTICAL]"
        "[SENTIMENTAL]Every morning coffee will remind them of how deeply you know their passions![/SENTIMENTAL]"
        "[CHAOTIC]Glue the keycaps onto the telescope and launch espresso beans at the neighbor's roof![/CHAOTIC]"
        "[PICK]Custom Brass Espresso Tamper ($65)[/PICK]"
        "[REASON]Practical enough for daily use, personal enough to spark Christmas joy![/REASON]";
    OnGeminiResponse(localMock.c_str(), 0);
#endif
}

// -----------------------------------------------------------------------------
// Procedural Holiday Art & UI Helpers
// -----------------------------------------------------------------------------
void DrawWrappedText(const char* text, Rectangle box, float fontSize, Color color, int maxChars = 9999) {
    std::string str(text);
    if ((int)str.length() > maxChars) str = str.substr(0, maxChars);

    float y = box.y;
    float lineHeight = fontSize * 1.35f;
    std::string line = "";
    std::string word = "";

    for (size_t i = 0; i <= str.length(); i++) {
        char c = (i < str.length()) ? str[i] : ' ';
        if (c == ' ' || c == '\n') {
            std::string testLine = line.empty() ? word : line + " " + word;
            if (MeasureText(testLine.c_str(), (int)fontSize) > box.width && !line.empty()) {
                DrawText(line.c_str(), (int)box.x, (int)y, (int)fontSize, color);
                y += lineHeight;
                line = word;
            } else {
                line = testLine;
            }
            word = "";
            if (c == '\n') {
                DrawText(line.c_str(), (int)box.x, (int)y, (int)fontSize, color);
                y += lineHeight;
                line = "";
            }
        } else {
            word += c;
        }
    }
    if (!line.empty()) {
        DrawText(line.c_str(), (int)box.x, (int)y, (int)fontSize, color);
    }
}

void DrawElfCharacter(int type, Vector2 pos, bool isSpeaking, float time) {
    float bounce = isSpeaking ? fabsf(sinf(time * 12.0f)) * 10.0f : sinf(time * 2.5f + type) * 3.0f;
    float tilt = (type == 2 && isSpeaking) ? sinf(time * 20.0f) * 0.15f : 0.0f;
    Vector2 p = { pos.x, pos.y - bounce };

    Color tunicColor = (type == 0) ? DARKGREEN : (type == 1) ? MAROON : PURPLE;
    Color hatColor   = (type == 0) ? LIME      : (type == 1) ? PINK   : ORANGE;

    // Body
    DrawEllipse((int)p.x, (int)p.y + 45, 34, 42, tunicColor);
    DrawRectangle((int)p.x - 32, (int)p.y + 40, 64, 10, BLACK); // Belt
    DrawRectangleLines((int)p.x - 8, (int)p.y + 38, 16, 14, GOLD); // Buckle

    // Head
    DrawCircle((int)p.x, (int)p.y, 28, BEIGE);
    
    // Pointy Ears
    DrawTriangle({p.x - 26, p.y - 4}, {p.x - 42, p.y - 12}, {p.x - 26, p.y + 8}, BEIGE);
    DrawTriangle({p.x + 26, p.y - 4}, {p.x + 26, p.y + 8}, {p.x + 42, p.y - 12}, BEIGE);

    // Hat
    DrawTriangle({p.x - 30, p.y - 18}, {p.x + 30, p.y - 18}, {p.x + tilt * 60.0f, p.y - 68}, hatColor);
    DrawCircle((int)(p.x + tilt * 60.0f), (int)p.y - 68, 7, WHITE);

    // Character-specific details
    if (type == 0) {
        // Practical Elf: Glasses + Clipboard
        DrawCircleLines((int)p.x - 10, (int)p.y - 2, 8, DARKBLUE);
        DrawCircleLines((int)p.x + 10, (int)p.y - 2, 8, DARKBLUE);
        DrawLine((int)p.x - 2, (int)p.y - 2, (int)p.x + 2, (int)p.y - 2, DARKBLUE);
        DrawRectangle((int)p.x + 25, (int)p.y + 20, 22, 28, BROWN);
        DrawRectangle((int)p.x + 28, (int)p.y + 23, 16, 22, RAYWHITE);
    } else if (type == 1) {
        // Sentimental Elf: Rosy cheeks + Heart
        DrawCircle((int)p.x - 14, (int)p.y + 6, 5, PINK);
        DrawCircle((int)p.x + 14, (int)p.y + 6, 5, PINK);
        DrawCircle((int)p.x - 10, (int)p.y - 3, 3, BLACK);
        DrawCircle((int)p.x + 10, (int)p.y - 3, 3, BLACK);
        DrawCircle((int)p.x, (int)p.y + 25, 8, RED);
    } else {
        // Chaotic Elf: Mismatched Goggles + Wild Grin
        DrawCircle((int)p.x - 10, (int)p.y - 3, 9, GOLD);
        DrawCircle((int)p.x - 10, (int)p.y - 3, 5, SKYBLUE);
        DrawCircle((int)p.x + 11, (int)p.y - 3, 12, DARKGRAY);
        DrawCircle((int)p.x + 11, (int)p.y - 3, 7, GREEN);
        DrawRectangle((int)p.x - 12, (int)p.y + 10, 24, 7, WHITE);
    }

    // Active spotlight ring
    if (isSpeaking) {
        DrawCircleLines((int)pos.x, (int)pos.y + 92, 42 + sinf(time * 8.0f) * 3.0f, GOLD);
    }
}

void DrawSanta(Vector2 pos, bool isSpeaking, float time) {
    float bounce = isSpeaking ? fabsf(sinf(time * 8.0f)) * 6.0f : 0.0f;
    Vector2 p = { pos.x, pos.y - bounce };

    // Coat
    DrawEllipse((int)p.x, (int)p.y + 55, 52, 50, RED);
    DrawRectangle((int)p.x - 8, (int)p.y + 15, 16, 85, WHITE); // Fur trim
    DrawRectangle((int)p.x - 50, (int)p.y + 55, 100, 14, BLACK); // Belt
    DrawRectangleLines((int)p.x - 12, (int)p.y + 52, 24, 20, GOLD);

    // Head & Beard
    DrawCircle((int)p.x, (int)p.y, 32, BEIGE);
    DrawCircle((int)p.x, (int)p.y + 20, 34, WHITE); // Fluffy beard
    DrawCircle((int)p.x - 16, (int)p.y + 14, 16, WHITE);
    DrawCircle((int)p.x + 16, (int)p.y + 14, 16, WHITE);

    // Eyes & Nose
    DrawCircle((int)p.x - 11, (int)p.y - 6, 3, BLACK);
    DrawCircle((int)p.x + 11, (int)p.y - 6, 3, BLACK);
    DrawCircle((int)p.x, (int)p.y + 2, 6, PINK);

    // Santa Hat
    DrawTriangle({p.x - 34, p.y - 20}, {p.x + 34, p.y - 20}, {p.x + 28, p.y - 72}, RED);
    DrawRectangleRounded({p.x - 36, p.y - 26, 72, 14}, 0.5f, 8, WHITE);
    DrawCircle((int)p.x + 28, (int)p.y - 72, 9, WHITE);
}

void HandleTextInput(std::string& target, int maxLen) {
    int key = GetCharPressed();
    while (key > 0) {
        if ((key >= 32) && (key <= 125) && ((int)target.length() < maxLen)) {
            target.push_back((char)key);
        }
        key = GetCharPressed();
    }
    if (IsKeyPressed(KEY_BACKSPACE) && !target.empty()) {
        target.pop_back();
    }
}

void DrawInputBox(Rectangle bounds, const char* label, std::string& text, bool active, bool maskText = false) {
    DrawText(label, (int)bounds.x, (int)bounds.y - 24, 18, GOLD);
    DrawRectangleRec(bounds, active ? Color{45, 25, 35, 255} : Color{30, 18, 25, 255});
    DrawRectangleLinesEx(bounds, active ? 3.0f : 1.5f, active ? GOLD : LIGHTGRAY);

    std::string display = maskText && !text.empty() ? std::string(text.length(), '*') : text;
    if (active && ((int)(g_time * 2.0f) % 2 == 0)) display += "|";

    DrawText(display.c_str(), (int)bounds.x + 12, (int)bounds.y + 12, 20, RAYWHITE);
}

// -----------------------------------------------------------------------------
// Main Frame Update & Render
// -----------------------------------------------------------------------------
void UpdateDrawFrame() {
    float dt = GetFrameTime();
    g_time += dt;

    if (g_shakeTimer > 0.0f) g_shakeTimer -= dt;

    // Update snow
    for (auto& s : g_snow) {
        s.pos.y += s.speed * dt;
        s.pos.x += sinf(g_time * 1.5f + s.drift) * 20.0f * dt;
        if (s.pos.y > 720) {
            s.pos.y = -10;
            s.pos.x = (float)GetRandomValue(0, 1280);
        }
    }

    // Input Handling
    if (g_state == STATE_INPUT) {
        if (IsKeyPressed(KEY_TAB)) g_activeInput = (g_activeInput + 1) % 3;

        Rectangle rInterests = { 340, 230, 600, 46 };
        Rectangle rBudget    = { 340, 320, 600, 46 };
        Rectangle rApiKey    = { 340, 410, 600, 46 };
        Rectangle rButton    = { 460, 500, 360, 60 };

        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            Vector2 m = GetMousePosition();
            if (CheckCollisionPointRec(m, rInterests)) g_activeInput = 0;
            else if (CheckCollisionPointRec(m, rBudget)) g_activeInput = 1;
            else if (CheckCollisionPointRec(m, rApiKey)) g_activeInput = 2;
            else if (CheckCollisionPointRec(m, rButton)) {
                AskSantasWorkshop(g_interests, g_budget, g_apiKey);
            }
        }

        if (g_activeInput == 0) HandleTextInput(g_interests, 65);
        else if (g_activeInput == 1) HandleTextInput(g_budget, 20);
        else if (g_activeInput == 2) HandleTextInput(g_apiKey, 60);

        if (IsKeyPressed(KEY_ENTER)) {
            AskSantasWorkshop(g_interests, g_budget, g_apiKey);
        }
    } else if (g_state == STATE_DEBATE || g_state == STATE_VERDICT) {
        g_typewriterChars += dt * 55.0f;

        Rectangle rNext = { 960, 620, 260, 52 };
        bool advance = IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) ||
                       (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), rNext));

        if (advance) {
            if (g_debateStage < 4) {
                g_debateStage++;
                g_typewriterChars = 0.0f;
                if (g_debateStage == 3) g_shakeTimer = 0.35f; // Chaotic Elf entrance shake!
                if (g_debateStage == 4) g_state = STATE_VERDICT;
            } else {
                // Reset for another gift search
                g_state = STATE_INPUT;
            }
        }
    }

    // -------------------------------------------------------------------------
    // Render Pass
    // -------------------------------------------------------------------------
    BeginDrawing();
    ClearBackground(Color{18, 24, 38, 255}); // Midnight North Pole sky

    Camera2D cam = { 0 };
    cam.zoom = 1.0f;
    if (g_shakeTimer > 0.0f) {
        cam.offset = { (float)GetRandomValue(-6, 6), (float)GetRandomValue(-6, 6) };
    }
    BeginMode2D(cam);

    // Workshop Cozy Wooden Wall & Window
    DrawRectangle(0, 480, 1280, 240, Color{68, 38, 24, 255}); // Floor
    DrawRectangle(60, 80, 220, 180, Color{12, 18, 32, 255});   // Night Window
    DrawRectangleLinesEx({60, 80, 220, 180}, 8, Color{92, 52, 32, 255});
    DrawLine(170, 80, 170, 260, Color{92, 52, 32, 255});
    DrawLine(60, 170, 280, 170, Color{92, 52, 32, 255});

    // Snowflakes
    for (const auto& s : g_snow) {
        DrawCircleV(s.pos, s.radius, Fade(WHITE, 0.75f));
    }

    // Festive Header Banner
    DrawText("SANTA'S WORKSHOP GIFT FINDER", 355, 32, 34, GOLD);
    DrawText("Powered by C++20, raylib & Gemini AI", 475, 72, 18, LIGHTGRAY);

    // -------------------------------------------------------------------------
    // State 1: Input Form
    // -------------------------------------------------------------------------
    if (g_state == STATE_INPUT) {
        DrawRectangleRounded({300, 140, 680, 460}, 0.05f, 12, Fade(BLACK, 0.65f));
        DrawRectangleRoundedLinesEx({300, 140, 680, 460}, 0.05f, 12, 2.0f, GOLD);

        DrawInputBox({340, 200, 600, 46}, "Recipient Interests:", g_interests, g_activeInput == 0);
        DrawInputBox({340, 295, 600, 46}, "Target Budget:", g_budget, g_activeInput == 1);
        DrawInputBox({340, 390, 600, 46}, "Gemini API Key (Leave blank for Demo Mode):", g_apiKey, g_activeInput == 2, true);

        Rectangle rButton = { 460, 475, 360, 60 };
        bool hover = CheckCollisionPointRec(GetMousePosition(), rButton);
        DrawRectangleRounded(rButton, 0.2f, 10, hover ? Color{210, 40, 50, 255} : MAROON);
        DrawRectangleRoundedLinesEx(rButton, 0.2f, 10, 2.0f, GOLD);
        DrawText("SUMMON THE ELVES!", 515, 493, 24, WHITE);

        if (g_result.error) {
            DrawText(g_result.santaReason.c_str(), 340, 555, 16, ORANGE);
        }
    }
    // -------------------------------------------------------------------------
    // State 2: Thinking Animation
    // -------------------------------------------------------------------------
    else if (g_state == STATE_THINKING) {
        DrawElfCharacter(0, {420, 360}, true, g_time);
        DrawElfCharacter(1, {640, 360}, true, g_time + 1.0f);
        DrawElfCharacter(2, {860, 360}, true, g_time + 2.0f);

        const char* dots = ((int)(g_time * 3) % 3 == 0) ? "." : ((int)(g_time * 3) % 3 == 1) ? ".." : "...";
        DrawText(TextFormat("Consulting the Naughty/Nice Ledger & Brainstorming Gifts%s", dots), 340, 510, 22, GOLD);
    }
    // -------------------------------------------------------------------------
    // State 3 & 4: Elf Debate & Santa's Verdict
    // -------------------------------------------------------------------------
    else if (g_state == STATE_DEBATE || g_state == STATE_VERDICT) {
        // Top Gift Cards
        const std::string gifts[3] = { g_result.gift1, g_result.gift2, g_result.gift3 };
        for (int i = 0; i < 3; i++) {
            Rectangle card = { 90.0f + i * 380.0f, 115.0f, 340.0f, 95.0f };
            bool isWinner = (g_state == STATE_VERDICT && gifts[i] == g_result.santaPick);
            DrawRectangleRounded(card, 0.1f, 8, isWinner ? Color{40, 85, 45, 240} : Fade(BLACK, 0.7f));
            DrawRectangleRoundedLinesEx(card, 0.1f, 8, isWinner ? 3.5f : 1.5f, isWinner ? GOLD : LIGHTGRAY);
            
            DrawText(TextFormat("OPTION #%d", i + 1), (int)card.x + 14, (int)card.y + 10, 15, GOLD);
            DrawWrappedText(gifts[i].c_str(), {card.x + 14, card.y + 32, card.width - 28, 55}, 17, WHITE);
        }

        // Characters on Stage
        DrawElfCharacter(0, {220, 330}, g_debateStage == 1, g_time);
        DrawText("Practical Elf", 162, 435, 18, LIME);

        DrawElfCharacter(1, {500, 330}, g_debateStage == 2, g_time);
        DrawText("Sentimental Elf", 432, 435, 18, PINK);

        DrawElfCharacter(2, {780, 330}, g_debateStage == 3, g_time);
        DrawText("Chaotic Elf", 732, 435, 18, ORANGE);

        DrawSanta({1080, 320}, g_debateStage == 4, g_time);
        DrawText("Santa Claus", 1028, 435, 18, GOLD);

        // Dialogue Box at Bottom
        Rectangle dialogueBox = { 70, 480, 1140, 195 };
        DrawRectangleRounded(dialogueBox, 0.06f, 10, Color{24, 16, 22, 245});
        DrawRectangleRoundedLinesEx(dialogueBox, 0.06f, 10, 2.5f, GOLD);

        std::string speaker = "";
        std::string body = "";
        Color speakerColor = GOLD;

        if (g_debateStage == 0) {
            speaker = "WORKSHOP ANNOUNCER";
            body = "The elves have crafted three tailored gift ideas! Click NEXT (or press SPACE) to hear the elves debate the options.";
            speakerColor = SKYBLUE;
        } else if (g_debateStage == 1) {
            speaker = "PRACTICAL ELF (Clipboards & Specs)";
            body = g_result.practicalLine;
            speakerColor = LIME;
        } else if (g_debateStage == 2) {
            speaker = "SENTIMENTAL ELF (Heartfelt & Cozy)";
            body = g_result.sentimentalLine;
            speakerColor = PINK;
        } else if (g_debateStage == 3) {
            speaker = "CHAOTIC ELF (Safety Goggles Optional)";
            body = g_result.chaoticLine;
            speakerColor = ORANGE;
        } else if (g_debateStage == 4) {
            speaker = ("SANTA'S FINAL PICK: " + g_result.santaPick);
            body = g_result.santaReason;
            speakerColor = GOLD;
        }

        DrawText(speaker.c_str(), 100, 500, 22, speakerColor);
        DrawWrappedText(body.c_str(), {100, 536, 1060, 90}, 21, RAYWHITE, (int)g_typewriterChars);

        // Next / Restart Button
        Rectangle rNext = { 960, 615, 230, 46 };
        bool hoverNext = CheckCollisionPointRec(GetMousePosition(), rNext);
        DrawRectangleRounded(rNext, 0.2f, 8, hoverNext ? DARKGREEN : Color{30, 90, 45, 255});
        DrawRectangleRoundedLinesEx(rNext, 0.2f, 8, 1.5f, GOLD);
        const char* btnLabel = (g_debateStage < 4) ? "NEXT [SPACE] ->" : "NEW SEARCH [SPACE]";
        DrawText(btnLabel, 982, 629, 18, WHITE);
    }

    EndMode2D();
    EndDrawing();
}

int main() {
    InitWindow(1280, 720, "Santa's Workshop Gift Finder");
    SetTargetFPS(60);

    for (int i = 0; i < 90; i++) {
        g_snow.push_back({
            {(float)GetRandomValue(0, 1280), (float)GetRandomValue(0, 720)},
            (float)GetRandomValue(25, 75),
            (float)GetRandomValue(2, 5),
            (float)GetRandomValue(0, 628) / 100.0f
        });
    }

#if defined(PLATFORM_WEB)
    emscripten_set_main_loop(UpdateDrawFrame, 0, 1);
#else
    while (!WindowShouldClose()) {
        UpdateDrawFrame();
    }
#endif

    CloseWindow();
    return 0;
}
