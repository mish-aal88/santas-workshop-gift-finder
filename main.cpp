#include "raylib/src/raylib.h"
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <cctype>

#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#endif

// -----------------------------------------------------------------------------
// Data Structures & State
// -----------------------------------------------------------------------------
enum AppState
{
    STATE_INPUT,
    STATE_THINKING,
    STATE_DEBATE,
    STATE_VERDICT
};

struct Snowflake
{
    Vector2 pos;
    float speed;
    float radius;
    float drift;
};

struct WorkshopResult
{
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

struct SavedGiftEntry
{
    std::string recipient;
    std::string interests;
    std::string budget;
    std::string santaPick;
    std::string gift1;
    std::string gift2;
    std::string gift3;
};

// Global state
static AppState g_state = STATE_INPUT;
static WorkshopResult g_result;
static std::string g_recipient = "Alex";
static std::string g_interests = "mechanical keyboards, astronomy, espresso";
static std::string g_budget = "$75";
static int g_activeInput = 0; // 0 = Recipient, 1 = Interests, 2 = Budget
static int g_searchCount = 0;

// Saved gift list state
static std::vector<SavedGiftEntry> g_savedGifts;
static bool g_showSavedDrawer = false;
static std::string g_statusBanner = "";
static float g_statusTimer = 0.0f;

// Animation & Debate timers
static float g_time = 0.0f;
static int g_debateStage = 0; // 0: Gifts reveal, 1: Practical, 2: Sentimental, 3: Chaotic, 4: Santa
static float g_typewriterChars = 0.0f;
static float g_shakeTimer = 0.0f;
static std::vector<Snowflake> g_snow;

// -----------------------------------------------------------------------------
// Helper: Tag Extraction, Budget Parsing & Dynamic Gift Generation
// -----------------------------------------------------------------------------
std::string ExtractTag(const std::string &text, const std::string &tag)
{
    std::string openTag = "[" + tag + "]";
    std::string closeTag = "[/" + tag + "]";
    size_t start = text.find(openTag);
    if (start == std::string::npos)
        return "A mysterious North Pole prototype!";
    start += openTag.length();
    size_t end = text.find(closeTag, start);
    if (end == std::string::npos)
        return text.substr(start);

    std::string extracted = text.substr(start, end - start);
    size_t first = extracted.find_first_not_of(" \n\r\t");
    size_t last = extracted.find_last_not_of(" \n\r\t");
    if (first == std::string::npos)
        return "";
    return extracted.substr(first, (last - first + 1));
}

double ParseBudgetAmount(const std::string &budgetStr)
{
    std::string num;
    bool seenDot = false;
    for (char c : budgetStr)
    {
        if (std::isdigit(static_cast<unsigned char>(c)))
        {
            num.push_back(c);
        }
        else if (c == '.' && !seenDot)
        {
            num.push_back(c);
            seenDot = true;
        }
        else if (!num.empty())
        {
            break;
        }
    }
    if (num.empty())
        return 75.0;
    double val = std::stod(num);
    if (budgetStr.find('k') != std::string::npos || budgetStr.find('K') != std::string::npos)
    {
        val *= 1000.0;
    }
    return std::max(5.0, val);
}

std::string FormatPrice(double amount)
{
    int rounded = (int)std::round(amount);
    if (rounded < 1)
        rounded = 1;
    return "$" + std::to_string(rounded);
}

std::string TrimCopy(const std::string &s)
{
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return "";
    size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

std::vector<std::string> SplitInterests(const std::string &raw)
{
    std::vector<std::string> items;
    std::string cur;
    for (char c : raw)
    {
        if (c == ',' || c == ';' || c == '/')
        {
            std::string t = TrimCopy(cur);
            if (!t.empty())
                items.push_back(t);
            cur.clear();
        }
        else
        {
            cur.push_back(c);
        }
    }
    std::string t = TrimCopy(cur);
    if (!t.empty())
        items.push_back(t);

    if (items.empty())
    {
        items.push_back("workshop gadgets");
        items.push_back("cozy desk gear");
        items.push_back("starry night trinkets");
    }
    while (items.size() < 3)
    {
        items.push_back(items[items.size() % 1]);
    }
    return items;
}

unsigned int ComputeWorkshopSeed(const std::string &recipient, const std::string &interests, const std::string &budget, int runIndex)
{
    unsigned int hash = 2166136261u ^ (unsigned int)(runIndex * 2654435761u);
    auto mixString = [&](const std::string &s, unsigned int salt)
    {
        hash ^= salt;
        for (unsigned char c : s)
        {
            hash ^= (unsigned char)std::tolower(c);
            hash *= 16777619u;
        }
    };
    mixString(recipient, 0x811c9dc5u);
    mixString(interests, 0x9e3779b9u);
    mixString(budget, 0x85ebca6bu);
    return hash;
}

void SetBannerMessage(const std::string &msg, float duration = 2.6f)
{
    g_statusBanner = msg;
    g_statusTimer = duration;
}

void SaveCurrentVerdictToList()
{
    if (!g_result.ready)
        return;

    std::string who = TrimCopy(g_recipient);
    if (who.empty())
    {
        who = "Friend #" + std::to_string(g_savedGifts.size() + 1);
    }

    SavedGiftEntry entry;
    entry.recipient = who;
    entry.interests = g_interests;
    entry.budget = g_budget;
    entry.santaPick = g_result.santaPick;
    entry.gift1 = g_result.gift1;
    entry.gift2 = g_result.gift2;
    entry.gift3 = g_result.gift3;

    g_savedGifts.push_back(entry);
    SetBannerMessage("Saved Santa's pick for " + entry.recipient + "!", 2.8f);
}

std::string BuildWorkshopPayload(const std::string &recipient, const std::string &interests, const std::string &budget)
{
    g_searchCount++;
    double cap = ParseBudgetAmount(budget);
    std::vector<std::string> topics = SplitInterests(interests);
    unsigned int seed = ComputeWorkshopSeed(recipient, interests, budget, g_searchCount);

    std::string who = TrimCopy(recipient);
    if (who.empty())
        who = "this gift recipient";

    static const char *lowTemplates[3][3] = {
        {"Mini Pocket ", "Travel-Size ", "Compact "},
        {"Starter ", "Desk-Clip ", "Handy "},
        {"Stocking ", "Budget ", "Portable "}};
    static const char *lowNouns[3][3] = {
        {"Field Guide", "Tinker Kit", "Quick-Reference Card"},
        {"Accessory Pack", "Cable/Part Organizers", "Keychain Tool"},
        {"Practice Set", "Mini Stand", "Sticker & Patch Pack"}};

    static const char *midTemplates[3][3] = {
        {"Workshop ", "Precision ", "Everyday "},
        {"Custom ", "Modder's ", "Studio "},
        {"Collector's ", "Benchtop ", "Tuned "}};
    static const char *midNouns[3][3] = {
        {"Edition Kit", "Hardware Bundle", "Setup Upgrade"},
        {"Toolkit", "Display Piece", "Daily Driver Gear"},
        {"Crate", "Tuning Set", "Companion Rig"}};

    static const char *highTemplates[3][3] = {
        {"Flagship ", "Pro-Grade ", "Masterwork "},
        {"North Pole Grand ", "Signature ", "Heavy-Duty "},
        {"Sleigh-Tier ", "Limited ", "Reference "}};
    static const char *highNouns[3][3] = {
        {"System Suite", "Command Station", "Complete Rig"},
        {"Archive Edition", "Collector's Vault", "Pro Setup"},
        {"Showpiece Bundle", "Master Kit", "Custom Build"}};

    int tierIdx = (cap <= 35.0) ? 0 : (cap <= 120.0) ? 1
                                                     : 2;
    const char *(*tmpl)[3] = (tierIdx == 0) ? lowTemplates : (tierIdx == 1) ? midTemplates
                                                                            : highTemplates;
    const char *(*nouns)[3] = (tierIdx == 0) ? lowNouns : (tierIdx == 1) ? midNouns
                                                                         : highNouns;

    int offset = (int)(seed % 3u);
    std::string tA = topics[(0 + offset) % topics.size()];
    std::string tB = topics[(1 + offset) % topics.size()];
    std::string tC = topics[(2 + offset) % topics.size()];

    double f1 = (tierIdx == 0) ? 0.68 : (tierIdx == 1) ? 0.72
                                                       : 0.76;
    double f2 = (tierIdx == 0) ? 0.82 : (tierIdx == 1) ? 0.85
                                                       : 0.88;
    double f3 = (tierIdx == 0) ? 0.93 : (tierIdx == 1) ? 0.95
                                                       : 0.97;

    f1 *= 0.94 + ((seed >> 2) % 10) * 0.01;
    f2 *= 0.94 + ((seed >> 6) % 10) * 0.01;
    f3 = std::min(0.99, f3 * (0.95 + ((seed >> 10) % 6) * 0.01));

    std::string g1 = std::string(tmpl[0][(seed) % 3]) + tA + " " + nouns[0][(seed >> 3) % 3] + " (" + FormatPrice(cap * f1) + ")";
    std::string g2 = std::string(tmpl[1][(seed >> 4) % 3]) + tB + " " + nouns[1][(seed >> 7) % 3] + " (" + FormatPrice(cap * f2) + ")";
    std::string g3 = std::string(tmpl[2][(seed >> 8) % 3]) + tC + " " + nouns[2][(seed >> 11) % 3] + " (" + FormatPrice(cap * f3) + ")";

    const std::string gifts[3] = {g1, g2, g3};
    int winnerIdx = (int)((seed >> 13) % 3u);
    std::string pick = gifts[winnerIdx];

    std::string practical =
        "For " + who + " on a " + FormatPrice(cap) + " budget, " + g1 + " delivers clean utility without wasting a cent.";
    std::string sentimental =
        who + " loves " + tB + ", and " + g2 + " will make Christmas morning feel genuinely personal and warm.";
    std::string chaotic =
        "Forget playing it safe for " + who + "—combine " + g1 + " with " + g3 + " for pure " + tC + " chaos!";

    std::string reason;
    if (winnerIdx == 0)
    {
        reason = "Ho ho ho! Practical Elf's pick (" + pick + ") wins for " + who + " within " + FormatPrice(cap) + "!";
    }
    else if (winnerIdx == 1)
    {
        reason = "Ho ho ho! Sentimental Elf's pick (" + pick + ") brings maximum holiday heart for " + who + "!";
    }
    else
    {
        reason = "Ho ho ho! Chaotic Elf pushed the envelope—Santa's taking " + pick + " for " + who + "!";
    }

    return "[GIFT1]" + g1 + "[/GIFT1]"
                            "[GIFT2]" +
           g2 + "[/GIFT2]"
                "[GIFT3]" +
           g3 + "[/GIFT3]"
                "[PRACTICAL]" +
           practical + "[/PRACTICAL]"
                       "[SENTIMENTAL]" +
           sentimental + "[/SENTIMENTAL]"
                         "[CHAOTIC]" +
           chaotic + "[/CHAOTIC]"
                     "[PICK]" +
           pick + "[/PICK]"
                  "[REASON]" +
           reason + "[/REASON]";
}

// -----------------------------------------------------------------------------
// Callback Exposed for Workshop Results
// -----------------------------------------------------------------------------
extern "C"
{
#if defined(PLATFORM_WEB)
    EMSCRIPTEN_KEEPALIVE
#endif
    void OnWorkshopResponse(const char *rawText, int isError)
    {
        if (isError || !rawText)
        {
            g_result.error = true;
            g_result.santaReason = "The North Pole carrier pigeon got lost in a blizzard!";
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

void AskSantasWorkshop(const std::string &recipient, const std::string &interests, const std::string &budget)
{
    g_state = STATE_THINKING;
    g_result.error = false;

    std::string payload = BuildWorkshopPayload(recipient, interests, budget);

#if defined(PLATFORM_WEB)
    EM_ASM({
        const payloadText = UTF8ToString($0);
        setTimeout(() => {
            Module.ccall('OnWorkshopResponse', null, ['string', 'number'], [payloadText, 0]);
        }, 600); }, payload.c_str());
#else
    OnWorkshopResponse(payload.c_str(), 0);
#endif
}

// -----------------------------------------------------------------------------
// Procedural Holiday Art & UI Helpers
// -----------------------------------------------------------------------------
void DrawWrappedText(const char *text, Rectangle box, float fontSize, Color color, int maxChars = 9999)
{
    std::string str(text);
    if ((int)str.length() > maxChars)
        str = str.substr(0, maxChars);

    float y = box.y;
    float lineHeight = fontSize * 1.35f;
    std::string line = "";
    std::string word = "";

    for (size_t i = 0; i <= str.length(); i++)
    {
        char c = (i < str.length()) ? str[i] : ' ';
        if (c == ' ' || c == '\n')
        {
            std::string testLine = line.empty() ? word : line + " " + word;
            if (MeasureText(testLine.c_str(), (int)fontSize) > box.width && !line.empty())
            {
                DrawText(line.c_str(), (int)box.x, (int)y, (int)fontSize, color);
                y += lineHeight;
                line = word;
            }
            else
            {
                line = testLine;
            }
            word = "";
            if (c == '\n')
            {
                DrawText(line.c_str(), (int)box.x, (int)y, (int)fontSize, color);
                y += lineHeight;
                line = "";
            }
        }
        else
        {
            word += c;
        }
    }
    if (!line.empty())
    {
        DrawText(line.c_str(), (int)box.x, (int)y, (int)fontSize, color);
    }
}

void DrawFestiveLightsAndOrnaments(float time)
{
    // Twinkling stars outside the window
    Vector2 stars[5] = {{110, 125}, {235, 115}, {145, 215}, {225, 225}, {170, 145}};
    for (int i = 0; i < 5; i++)
    {
        float pulse = 0.45f + 0.55f * fabsf(sinf(time * 3.0f + i * 1.3f));
        DrawCircleV(stars[i], 2.5f + pulse * 1.5f, Fade(GOLD, pulse));
    }

    // Hanging Christmas string lights across the top edge
    Color bulbColors[5] = {RED, GOLD, LIME, SKYBLUE, PINK};
    int count = 18;
    float spacing = 1280.0f / (float)(count - 1);
    for (int i = 0; i < count; i++)
    {
        float x1 = i * spacing;
        float y1 = 10.0f + sinf(i * 0.65f) * 5.0f;
        if (i < count - 1)
        {
            float x2 = (i + 1) * spacing;
            float y2 = 10.0f + sinf((i + 1) * 0.65f) * 5.0f;
            DrawLineEx({x1, y1}, {x2, y2}, 2.0f, DARKGREEN);
        }
        float sway = sinf(time * 2.6f + i * 0.7f) * 2.5f;
        float bx = x1 + sway;
        float by = y1 + 11.0f;
        DrawLine((int)x1, (int)y1, (int)bx, (int)by - 4, DARKGRAY);
        Color col = bulbColors[i % 5];
        float glow = 0.65f + 0.35f * sinf(time * 4.0f + i);
        DrawCircle((int)bx, (int)by, 8.0f, Fade(col, 0.25f * glow));
        DrawCircle((int)bx, (int)by, 5.0f, col);
    }

    // Hanging ornaments on upper-right corner
    float ornamentX[3] = {1120.0f, 1175.0f, 1230.0f};
    float lengths[3] = {52.0f, 74.0f, 44.0f};
    Color oColors[3] = {RED, GOLD, Color{34, 139, 34, 255}};
    for (int i = 0; i < 3; i++)
    {
        float swing = sinf(time * 2.0f + i * 1.2f) * 5.0f;
        float ox = ornamentX[i] + swing;
        float oy = 18.0f + lengths[i];
        DrawLineEx({ornamentX[i], 18.0f}, {ox, oy}, 2.0f, GOLD);
        DrawRectangle((int)ox - 4, (int)oy - 14, 8, 5, GOLD);
        DrawCircle((int)ox, (int)oy, 13.0f, oColors[i]);
        DrawCircleLines((int)ox, (int)oy, 13.0f, Fade(WHITE, 0.45f));
        DrawCircle((int)ox - 4, (int)oy - 4, 3.0f, Fade(WHITE, 0.7f));
    }
}

void DrawElfCharacter(int type, Vector2 pos, bool isSpeaking, float time)
{
    float bounce = isSpeaking ? fabsf(sinf(time * 12.0f)) * 10.0f : sinf(time * 2.5f + type) * 3.0f;
    float tilt = (type == 2 && isSpeaking) ? sinf(time * 20.0f) * 0.15f : 0.0f;
    Vector2 p = {pos.x, pos.y - bounce};

    Color tunicColor = (type == 0) ? DARKGREEN : (type == 1) ? MAROON
                                                             : PURPLE;
    Color hatColor = (type == 0) ? LIME : (type == 1) ? PINK
                                                      : ORANGE;

    // Body
    DrawEllipse((int)p.x, (int)p.y + 45, 34, 42, tunicColor);
    DrawRectangle((int)p.x - 32, (int)p.y + 40, 64, 10, BLACK);    // Belt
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
    if (type == 0)
    {
        // Practical Elf: Glasses + Clipboard
        DrawCircleLines((int)p.x - 10, (int)p.y - 2, 8, DARKBLUE);
        DrawCircleLines((int)p.x + 10, (int)p.y - 2, 8, DARKBLUE);
        DrawLine((int)p.x - 2, (int)p.y - 2, (int)p.x + 2, (int)p.y - 2, DARKBLUE);
        DrawRectangle((int)p.x + 25, (int)p.y + 20, 22, 28, BROWN);
        DrawRectangle((int)p.x + 28, (int)p.y + 23, 16, 22, RAYWHITE);
    }
    else if (type == 1)
    {
        // Sentimental Elf: Rosy cheeks + Heart
        DrawCircle((int)p.x - 14, (int)p.y + 6, 5, PINK);
        DrawCircle((int)p.x + 14, (int)p.y + 6, 5, PINK);
        DrawCircle((int)p.x - 10, (int)p.y - 3, 3, BLACK);
        DrawCircle((int)p.x + 10, (int)p.y - 3, 3, BLACK);
        DrawCircle((int)p.x, (int)p.y + 25, 8, RED);
    }
    else
    {
        // Chaotic Elf: Mismatched Goggles + Wild Grin
        DrawCircle((int)p.x - 10, (int)p.y - 3, 9, GOLD);
        DrawCircle((int)p.x - 10, (int)p.y - 3, 5, SKYBLUE);
        DrawCircle((int)p.x + 11, (int)p.y - 3, 12, DARKGRAY);
        DrawCircle((int)p.x + 11, (int)p.y - 3, 7, GREEN);
        DrawRectangle((int)p.x - 12, (int)p.y + 10, 24, 7, WHITE);
    }

    // Active spotlight ring
    if (isSpeaking)
    {
        DrawCircleLines((int)pos.x, (int)pos.y + 92, 42 + sinf(time * 8.0f) * 3.0f, GOLD);
    }
}

void DrawSanta(Vector2 pos, bool isSpeaking, float time)
{
    float bounce = isSpeaking ? fabsf(sinf(time * 8.0f)) * 6.0f : 0.0f;
    Vector2 p = {pos.x, pos.y - bounce};

    // Coat
    DrawEllipse((int)p.x, (int)p.y + 55, 52, 50, RED);
    DrawRectangle((int)p.x - 8, (int)p.y + 15, 16, 85, WHITE);   // Fur trim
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
    DrawCircle((int)(p.x + 28), (int)p.y - 72, 9, WHITE);
}

void HandleTextInput(std::string &target, int maxLen)
{
    int key = GetCharPressed();
    while (key > 0)
    {
        if ((key >= 32) && (key <= 125) && ((int)target.length() < maxLen))
        {
            target.push_back((char)key);
        }
        key = GetCharPressed();
    }
    if (IsKeyPressed(KEY_BACKSPACE) && !target.empty())
    {
        target.pop_back();
    }
}

void DrawInputBox(Rectangle bounds, const char *label, std::string &text, bool active, bool maskText = false)
{
    DrawText(label, (int)bounds.x, (int)bounds.y - 22, 17, GOLD);
    DrawRectangleRec(bounds, active ? Color{48, 24, 34, 255} : Color{26, 16, 24, 255});
    DrawRectangleLinesEx(bounds, active ? 3.0f : 1.5f, active ? GOLD : LIGHTGRAY);

    std::string display = maskText && !text.empty() ? std::string(text.length(), '*') : text;
    if (active && ((int)(g_time * 2.0f) % 2 == 0))
        display += "|";

    DrawText(display.c_str(), (int)bounds.x + 12, (int)bounds.y + 11, 20, RAYWHITE);
}

void DrawSavedListDrawer()
{
    if (!g_showSavedDrawer)
        return;

    Rectangle panel = {730, 105, 510, 495};
    DrawRectangleRounded(panel, 0.04f, 10, Color{18, 22, 34, 248});
    DrawRectangleRoundedLinesEx(panel, 0.04f, 10, 2.5f, GOLD);

    DrawText("SAVED GIFT LIST", (int)panel.x + 20, (int)panel.y + 16, 22, GOLD);
    DrawText(TextFormat("Total: %d", (int)g_savedGifts.size()), (int)panel.x + 210, (int)panel.y + 20, 17, LIGHTGRAY);

    Rectangle closeBtn = {panel.x + panel.width - 95, panel.y + 14, 75, 28};
    DrawRectangleRounded(closeBtn, 0.2f, 6, MAROON);
    DrawRectangleRoundedLinesEx(closeBtn, 0.2f, 6, 1.5f, GOLD);
    DrawText("CLOSE", (int)closeBtn.x + 14, (int)closeBtn.y + 6, 15, WHITE);

    if (g_savedGifts.empty())
    {
        DrawText("No gifts saved yet.", (int)panel.x + 20, (int)panel.y + 80, 19, LIGHTGRAY);
        DrawText("Reach Santa's Verdict and click SAVE GIFT.", (int)panel.x + 20, (int)panel.y + 110, 17, SKYBLUE);
        return;
    }

    int maxVisible = 4;
    int startIdx = std::max(0, (int)g_savedGifts.size() - maxVisible);
    float yCursor = panel.y + 58;

    for (int i = startIdx; i < (int)g_savedGifts.size(); i++)
    {
        const auto &item = g_savedGifts[i];
        Rectangle row = {panel.x + 18, yCursor, panel.width - 36, 98};
        DrawRectangleRounded(row, 0.08f, 8, Fade(BLACK, 0.55f));
        DrawRectangleRoundedLinesEx(row, 0.08f, 8, 1.2f, Fade(GOLD, 0.7f));

        DrawText(TextFormat("%d. %s (%s)", i + 1, item.recipient.c_str(), item.budget.c_str()),
                 (int)row.x + 12, (int)row.y + 8, 17, LIME);
        DrawWrappedText(item.santaPick.c_str(), {row.x + 12, row.y + 30, row.width - 115, 42}, 16, WHITE);
        DrawText(TextFormat("Interests: %s", item.interests.c_str()),
                 (int)row.x + 12, (int)row.y + 74, 13, LIGHTGRAY);

        Rectangle removeBtn = {row.x + row.width - 86, row.y + 34, 74, 28};
        DrawRectangleRounded(removeBtn, 0.2f, 6, Color{110, 25, 35, 255});
        DrawRectangleRoundedLinesEx(removeBtn, 0.2f, 6, 1.2f, LIGHTGRAY);
        DrawText("REMOVE", (int)removeBtn.x + 10, (int)removeBtn.y + 7, 13, WHITE);

        yCursor += 106.0f;
    }
}

void HandleSavedDrawerClicks(Vector2 mousePos)
{
    if (!g_showSavedDrawer)
        return;

    Rectangle panel = {730, 105, 510, 495};
    Rectangle closeBtn = {panel.x + panel.width - 95, panel.y + 14, 75, 28};
    if (CheckCollisionPointRec(mousePos, closeBtn))
    {
        g_showSavedDrawer = false;
        return;
    }

    int maxVisible = 4;
    int startIdx = std::max(0, (int)g_savedGifts.size() - maxVisible);
    float yCursor = panel.y + 58;

    for (int i = startIdx; i < (int)g_savedGifts.size(); i++)
    {
        Rectangle row = {panel.x + 18, yCursor, panel.width - 36, 98};
        Rectangle removeBtn = {row.x + row.width - 86, row.y + 34, 74, 28};
        if (CheckCollisionPointRec(mousePos, removeBtn))
        {
            g_savedGifts.erase(g_savedGifts.begin() + i);
            SetBannerMessage("Removed saved gift entry.", 2.0f);
            return;
        }
        yCursor += 106.0f;
    }
}

// -----------------------------------------------------------------------------
// Main Frame Update & Render
// -----------------------------------------------------------------------------
void UpdateDrawFrame()
{
    float dt = GetFrameTime();
    g_time += dt;

    if (g_shakeTimer > 0.0f)
        g_shakeTimer -= dt;
    if (g_statusTimer > 0.0f)
    {
        g_statusTimer -= dt;
        if (g_statusTimer <= 0.0f)
            g_statusBanner.clear();
    }

    // Update snow
    for (auto &s : g_snow)
    {
        s.pos.y += s.speed * dt;
        s.pos.x += sinf(g_time * 1.5f + s.drift) * 20.0f * dt;
        if (s.pos.y > 720)
        {
            s.pos.y = -10;
            s.pos.x = (float)GetRandomValue(0, 1280);
        }
    }

    // Global shortcut to toggle Saved List drawer
    if (IsKeyPressed(KEY_L))
    {
        g_showSavedDrawer = !g_showSavedDrawer;
    }

    Rectangle rListToggle = {1045, 28, 195, 38};
    bool clickedListToggle = IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), rListToggle);
    if (clickedListToggle)
    {
        g_showSavedDrawer = !g_showSavedDrawer;
    }
    else if (g_showSavedDrawer && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
    {
        HandleSavedDrawerClicks(GetMousePosition());
    }

    // Input & State Handling
    if (!g_showSavedDrawer)
    {
        if (g_state == STATE_INPUT)
        {
            if (IsKeyPressed(KEY_TAB))
                g_activeInput = (g_activeInput + 1) % 3;

            Rectangle rRecipient = {340, 205, 600, 44};
            Rectangle rInterests = {340, 295, 600, 44};
            Rectangle rBudget = {340, 385, 600, 44};
            Rectangle rButton = {460, 465, 360, 56};

            if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
            {
                Vector2 m = GetMousePosition();
                if (CheckCollisionPointRec(m, rRecipient))
                    g_activeInput = 0;
                else if (CheckCollisionPointRec(m, rInterests))
                    g_activeInput = 1;
                else if (CheckCollisionPointRec(m, rBudget))
                    g_activeInput = 2;
                else if (CheckCollisionPointRec(m, rButton))
                {
                    AskSantasWorkshop(g_recipient, g_interests, g_budget);
                }
            }

            if (g_activeInput == 0)
                HandleTextInput(g_recipient, 32);
            else if (g_activeInput == 1)
                HandleTextInput(g_interests, 65);
            else if (g_activeInput == 2)
                HandleTextInput(g_budget, 20);

            if (IsKeyPressed(KEY_ENTER))
            {
                AskSantasWorkshop(g_recipient, g_interests, g_budget);
            }
        }
        else if (g_state == STATE_DEBATE || g_state == STATE_VERDICT)
        {
            g_typewriterChars += dt * 55.0f;

            Rectangle rAskAgain = {680, 615, 175, 46};
            Rectangle rSaveGift = {865, 615, 145, 46};
            Rectangle rNext = {1020, 615, 170, 46};

            bool askAgainTriggered = IsKeyPressed(KEY_R) ||
                                     (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), rAskAgain));
            bool saveTriggered = (g_state == STATE_VERDICT) &&
                                 (IsKeyPressed(KEY_S) ||
                                  (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), rSaveGift)));
            bool advance = IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) ||
                           (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), rNext));

            if (askAgainTriggered)
            {
                AskSantasWorkshop(g_recipient, g_interests, g_budget);
            }
            else if (saveTriggered)
            {
                SaveCurrentVerdictToList();
            }
            else if (advance)
            {
                if (g_debateStage < 4)
                {
                    g_debateStage++;
                    g_typewriterChars = 0.0f;
                    if (g_debateStage == 3)
                        g_shakeTimer = 0.35f;
                    if (g_debateStage == 4)
                        g_state = STATE_VERDICT;
                }
                else
                {
                    g_state = STATE_INPUT;
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // Render Pass
    // -------------------------------------------------------------------------
    BeginDrawing();
    ClearBackground(Color{16, 24, 38, 255}); // Midnight North Pole sky

    Camera2D cam = {0};
    cam.zoom = 1.0f;
    if (g_shakeTimer > 0.0f)
    {
        cam.offset = {(float)GetRandomValue(-6, 6), (float)GetRandomValue(-6, 6)};
    }
    BeginMode2D(cam);

    // Workshop Floor & Night Window
    DrawRectangle(0, 480, 1280, 240, Color{64, 34, 22, 255}); // Cozy wooden floor
    DrawRectangle(0, 476, 1280, 6, Color{34, 142, 54, 255});  // Festive trim strip
    DrawRectangle(60, 80, 220, 180, Color{12, 18, 32, 255});  // Night Window
    DrawRectangleLinesEx({60, 80, 220, 180}, 8, Color{92, 52, 32, 255});
    DrawLine(170, 80, 170, 260, Color{92, 52, 32, 255});
    DrawLine(60, 170, 280, 170, Color{92, 52, 32, 255});

    // Snowflakes & Holiday Lights/Ornaments
    for (const auto &s : g_snow)
    {
        DrawCircleV(s.pos, s.radius, Fade(WHITE, 0.75f));
    }
    DrawFestiveLightsAndOrnaments(g_time);

    // Festive Header Banner & Saved List Button
    DrawText("SANTA'S WORKSHOP GIFT FINDER", 315, 30, 32, GOLD);
    DrawText("Powered by C++20 & raylib", 495, 68, 17, LIGHTGRAY);

    bool hoverList = CheckCollisionPointRec(GetMousePosition(), rListToggle);
    DrawRectangleRounded(rListToggle, 0.2f, 8, hoverList ? Color{180, 35, 45, 255} : Color{135, 25, 35, 255});
    DrawRectangleRoundedLinesEx(rListToggle, 0.2f, 8, 1.5f, GOLD);
    DrawText(TextFormat("SAVED LIST (%d) [L]", (int)g_savedGifts.size()), 1060, 39, 16, WHITE);

    if (!g_statusBanner.empty())
    {
        DrawRectangleRounded({440, 92, 400, 28}, 0.2f, 6, Color{25, 75, 40, 235});
        DrawText(g_statusBanner.c_str(), 456, 98, 16, GOLD);
    }

    // -------------------------------------------------------------------------
    // State 1: Input Form
    // -------------------------------------------------------------------------
    if (g_state == STATE_INPUT)
    {
        DrawRectangleRounded({300, 150, 680, 405}, 0.05f, 12, Fade(BLACK, 0.68f));
        DrawRectangleRoundedLinesEx({300, 150, 680, 405}, 0.05f, 12, 2.5f, GOLD);

        DrawInputBox({340, 205, 600, 44}, "Recipient Name:", g_recipient, g_activeInput == 0);
        DrawInputBox({340, 295, 600, 44}, "Recipient Interests:", g_interests, g_activeInput == 1);
        DrawInputBox({340, 385, 600, 44}, "Target Budget:", g_budget, g_activeInput == 2);

        Rectangle rButton = {460, 465, 360, 56};
        bool hover = CheckCollisionPointRec(GetMousePosition(), rButton);
        DrawRectangleRounded(rButton, 0.2f, 10, hover ? Color{210, 40, 50, 255} : MAROON);
        DrawRectangleRoundedLinesEx(rButton, 0.2f, 10, 2.0f, GOLD);
        DrawText("SUMMON THE ELVES!", 515, 481, 23, WHITE);

        if (g_result.error)
        {
            DrawText(g_result.santaReason.c_str(), 340, 532, 16, ORANGE);
        }
    }
    // -------------------------------------------------------------------------
    // State 2: Thinking Animation
    // -------------------------------------------------------------------------
    else if (g_state == STATE_THINKING)
    {
        DrawElfCharacter(0, {420, 360}, true, g_time);
        DrawElfCharacter(1, {640, 360}, true, g_time + 1.0f);
        DrawElfCharacter(2, {860, 360}, true, g_time + 2.0f);

        const char *dots = ((int)(g_time * 3) % 3 == 0) ? "." : ((int)(g_time * 3) % 3 == 1) ? ".."
                                                                                             : "...";
        DrawText(TextFormat("Consulting the Naughty/Nice Ledger & Brainstorming Gifts%s", dots), 340, 510, 22, GOLD);
    }
    // -------------------------------------------------------------------------
    // State 3 & 4: Elf Debate & Santa's Verdict
    // -------------------------------------------------------------------------
    else if (g_state == STATE_DEBATE || g_state == STATE_VERDICT)
    {
        const std::string gifts[3] = {g_result.gift1, g_result.gift2, g_result.gift3};
        for (int i = 0; i < 3; i++)
        {
            Rectangle card = {90.0f + i * 380.0f, 122.0f, 340.0f, 92.0f};
            bool isWinner = (g_state == STATE_VERDICT && gifts[i] == g_result.santaPick);
            DrawRectangleRounded(card, 0.1f, 8, isWinner ? Color{36, 86, 44, 245} : Fade(BLACK, 0.72f));
            DrawRectangleRoundedLinesEx(card, 0.1f, 8, isWinner ? 3.5f : 1.5f, isWinner ? GOLD : LIGHTGRAY);

            DrawText(TextFormat("OPTION #%d%s", i + 1, isWinner ? "  ★ SANTA'S PICK" : ""),
                     (int)card.x + 14, (int)card.y + 10, 15, isWinner ? GOLD : SKYBLUE);
            DrawWrappedText(gifts[i].c_str(), {card.x + 14, card.y + 32, card.width - 28, 52}, 17, WHITE);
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
        Rectangle dialogueBox = {70, 480, 1140, 195};
        DrawRectangleRounded(dialogueBox, 0.06f, 10, Color{24, 16, 22, 245});
        DrawRectangleRoundedLinesEx(dialogueBox, 0.06f, 10, 2.5f, GOLD);

        std::string speaker = "";
        std::string body = "";
        Color speakerColor = GOLD;

        if (g_debateStage == 0)
        {
            speaker = "WORKSHOP ANNOUNCER";
            body = "The elves have crafted three tailored gift ideas! Click NEXT (or press SPACE) to hear the elves debate the options.";
            speakerColor = SKYBLUE;
        }
        else if (g_debateStage == 1)
        {
            speaker = "PRACTICAL ELF (Clipboards & Specs)";
            body = g_result.practicalLine;
            speakerColor = LIME;
        }
        else if (g_debateStage == 2)
        {
            speaker = "SENTIMENTAL ELF (Heartfelt & Cozy)";
            body = g_result.sentimentalLine;
            speakerColor = PINK;
        }
        else if (g_debateStage == 3)
        {
            speaker = "CHAOTIC ELF (Safety Goggles Optional)";
            body = g_result.chaoticLine;
            speakerColor = ORANGE;
        }
        else if (g_debateStage == 4)
        {
            speaker = ("SANTA'S FINAL PICK: " + g_result.santaPick);
            body = g_result.santaReason;
            speakerColor = GOLD;
        }

        DrawText(speaker.c_str(), 100, 500, 21, speakerColor);
        DrawWrappedText(body.c_str(), {100, 536, 560, 115}, 20, RAYWHITE, (int)g_typewriterChars);

        // Action Buttons inside Dialogue Box
        Rectangle rAskAgain = {680, 615, 175, 46};
        bool hoverAskAgain = CheckCollisionPointRec(GetMousePosition(), rAskAgain);
        DrawRectangleRounded(rAskAgain, 0.2f, 8, hoverAskAgain ? Color{45, 75, 130, 255} : Color{30, 50, 95, 255});
        DrawRectangleRoundedLinesEx(rAskAgain, 0.2f, 8, 1.5f, GOLD);
        DrawText("ASK AGAIN [R]", 698, 629, 16, WHITE);

        Rectangle rSaveGift = {865, 615, 145, 46};
        bool canSave = (g_state == STATE_VERDICT);
        bool hoverSave = canSave && CheckCollisionPointRec(GetMousePosition(), rSaveGift);
        Color saveBg = !canSave ? Color{45, 45, 50, 220} : (hoverSave ? Color{195, 140, 20, 255} : Color{150, 105, 15, 255});
        DrawRectangleRounded(rSaveGift, 0.2f, 8, saveBg);
        DrawRectangleRoundedLinesEx(rSaveGift, 0.2f, 8, 1.5f, canSave ? GOLD : GRAY);
        DrawText("SAVE [S]", 896, 629, 16, canSave ? WHITE : LIGHTGRAY);

        Rectangle rNext = {1020, 615, 170, 46};
        bool hoverNext = CheckCollisionPointRec(GetMousePosition(), rNext);
        DrawRectangleRounded(rNext, 0.2f, 8, hoverNext ? DARKGREEN : Color{30, 90, 45, 255});
        DrawRectangleRoundedLinesEx(rNext, 0.2f, 8, 1.5f, GOLD);
        const char *btnLabel = (g_debateStage < 4) ? "NEXT [SPACE] ->" : "NEW SEARCH";
        DrawText(btnLabel, 1038, 629, 16, WHITE);
    }

    // Draw Saved List Overlay Drawer if open
    DrawSavedListDrawer();

    EndMode2D();
    EndDrawing();
}

int main()
{
    InitWindow(1280, 720, "Santa's Workshop Gift Finder");
    SetTargetFPS(60);

    for (int i = 0; i < 90; i++)
    {
        g_snow.push_back({{(float)GetRandomValue(0, 1280), (float)GetRandomValue(0, 720)},
                          (float)GetRandomValue(25, 75),
                          (float)GetRandomValue(2, 5),
                          (float)GetRandomValue(0, 628) / 100.0f});
    }

#if defined(PLATFORM_WEB)
    emscripten_set_main_loop(UpdateDrawFrame, 0, 1);
#else
    while (!WindowShouldClose())
    {
        UpdateDrawFrame();
    }
#endif

    CloseWindow();
    return 0;
}

