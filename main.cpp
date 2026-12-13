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

struct RealGiftItem
{
    std::string name;
    double basePrice;
};

struct TopicCatalog
{
    const char *category;
    const char *keywords[6];
    std::vector<RealGiftItem> low;  // roughly <= $35
    std::vector<RealGiftItem> mid;  // roughly $36 - $120
    std::vector<RealGiftItem> high; // roughly > $120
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
// Helper: Tag Extraction, Budget Parsing & Real Gift Matching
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

std::string ToLowerCopy(const std::string &s)
{
    std::string out = s;
    for (char &c : out)
    {
        c = (char)std::tolower((unsigned char)c);
    }
    return out;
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
        items.push_back("desk setup");
        items.push_back("reading");
        items.push_back("coffee");
    }
    return items;
}

unsigned int ComputeWorkshopSeed(const std::string &recipient, const std::string &interests, const std::string &budget, int runIndex)
{
    unsigned int hash = 2166136261u ^ (unsigned int)(runIndex * 2654435761u);
    auto mixString = [&](const std::string &s, unsigned int salt) {
        hash ^= salt;
        for (unsigned char c : s)
        {
            hash ^= (unsigned char)std::tolower((unsigned char)c);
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

const std::vector<TopicCatalog> &GetGiftCatalog()
{
    static const std::vector<TopicCatalog> catalog = {
        {
            "Mechanical Keyboards",
            {"keyboard", "keycap", "switch", "mechanical", "typing", "desk"},
            {
                {"Mechanical Switch Tester", 18.0},
                {"Coiled Aviator USB-C Cable", 24.0},
                {"Lubed Switch Puller & Brush Kit", 15.0},
                {"PBT Novelty Keycap Set", 29.0},
            },
            {
                {"Keychron C3 Pro / Compact Mechanical Keyboard", 65.0},
                {"Gateron / Cherry Tactile Switch Pack (90x)", 42.0},
                {"Double-Shot PBT Keycap Set", 55.0},
                {"Artisan Resin Keycap & Desk Mat Bundle", 68.0},
            },
            {
                {"Custom Aluminum 75% Gasket Keyboard Kit", 165.0},
                {"Keychron Q1 / Wireless Pro Mechanical Keyboard", 189.0},
                {"GMK-Style Keycap Set + Desk Mat + Cable Bundle", 210.0},
            },
        },
        {
            "Astronomy",
            {"astronomy", "space", "star", "telescope", "planet", "sky"},
            {
                {"Planisphere Star Wheel & Red Flashlight", 19.0},
                {"Turn Left at Orion Stargazing Book", 24.0},
                {"Glow-in-the-Dark Constellation Poster", 16.0},
                {"Moon Phase Desk Globe", 28.0},
            },
            {
                {"Celestron FirstScope / Tabletop Dobsonian", 75.0},
                {"Galileo / Lunar Telescope Eyepiece Kit", 58.0},
                {"Star Projector Night Light", 45.0},
                {"10x42 Stargazing Binoculars", 89.0},
            },
            {
                {"Sky-Watcher Heritage / Tabletop Dobsonian Telescope", 240.0},
                {"Computerized GoTo Star Tracker Mount", 295.0},
                {"Deep-Sky Binoculars + Tripod + Star Atlas Bundle", 265.0},
            },
        },
        {
            "Espresso & Coffee",
            {"espresso", "coffee", "latte", "pour over", "bean", "cafe"},
            {
                {"WDT Espresso Distribution Tool", 16.0},
                {"Double-Wall Glass Espresso Cups (Set of 2)", 22.0},
                {"Specialty Single-Origin Coffee Beans", 21.0},
                {"Digital Pocket Coffee Scale", 27.0},
            },
            {
                {"Hario V60 Pour-Over Glass Carafe & Kettle Set", 64.0},
                {"Calibrated Espresso Tamper + Knock Box", 52.0},
                {"Fellow Carter / Insulated Travel Mug", 38.0},
                {"Handheld Milk Frother + Latte Art Pitcher", 44.0},
            },
            {
                {"1Zpresso Manual Burr Coffee Grinder", 155.0},
                {"Breville / Lever Espresso Starter Bundle", 280.0},
                {"Gooseneck Variable-Temp Kettle + Scale Kit", 195.0},
            },
        },
        {
            "Gaming",
            {"game", "gaming", "gamer", "controller", "pc", "esports"},
            {
                {"Thumbstick Grip Caps & Cable Clips", 14.0},
                {"XL Stitched Gaming Mousepad", 22.0},
                {"Game Gift Card / Indie Game Bundle", 25.0},
                {"Controller Charging Dock", 29.0},
            },
            {
                {"Hall-Effect Wireless Gamepad", 55.0},
                {"Lightweight Wireless Gaming Mouse", 69.0},
                {"Closed-Back Gaming Headset", 64.0},
                {"Under-Desk Headphone & Controller Stand", 39.0},
            },
            {
                {"Pro Wireless Gaming Mouse + Glass/Cloth Pad", 150.0},
                {"High-Refresh Gaming Monitor Upgrade", 240.0},
                {"Wireless Pro Headset + Hall-Effect Controller", 220.0},
            },
        },
        {
            "Coding & Tech",
            {"code", "coding", "programming", "linux", "tech", "software"},
            {
                {"USB-C Multiport Hub / Dongle", 24.0},
                {"Magnetic Screw Driver Precision Kit", 20.0},
                {"NFC / RFID Maker Starter Pack", 18.0},
                {"Developer Sticker & Cable Tie Pack", 12.0},
            },
            {
                {"Raspberry Pi Pico / Microcontroller Starter Kit", 48.0},
                {"100W GaN Fast Charger + Braided Cables", 59.0},
                {"Portable NVMe SSD Enclosure + 1TB Drive", 85.0},
                {"E-Ink Desk Notes / Timer Gadget", 62.0},
            },
            {
                {"Raspberry Pi 5 Complete Maker Kit", 145.0},
                {"2TB Portable NVMe SSD + Thunderbolt Dock", 230.0},
                {"Ultrawide / High-DPI Coding Monitor Arm Setup", 260.0},
            },
        },
        {
            "Reading & Books",
            {"book", "reading", "novel", "manga", "literature", "study"},
            {
                {"Clip-On Warm Book Light", 16.0},
                {"Brass Page Marker & Leather Bookmark", 14.0},
                {"Classic Novella / Paperback Box Set", 24.0},
                {"Page-Holder Ring & Reading Journal", 19.0},
            },
            {
                {"Hardcover Illustrated Classics Set", 62.0},
                {"Boxed Manga / Fiction Trilogy", 54.0},
                {"Ergonomic Reading Cushion + Book Stand", 48.0},
            },
            {
                {"E-Reader (Kindle / Kobo) + Fabric Case", 165.0},
                {"Complete Collector's Hardcover Box Set", 185.0},
                {"Reading Chair Throw + E-Reader Bundle", 210.0},
            },
        },
        {
            "Art & Design",
            {"art", "drawing", "sketch", "paint", "design", "illustration"},
            {
                {"Sketchbook (Heavyweight Mixed Media) + Fineliners", 18.0},
                {"Watercolor Travel Pan Set", 23.0},
                {"Kneaded Erasers, Blending Stumps & Charcoal", 15.0},
            },
            {
                {"Alcohol Marker Set (48/60 Colors)", 56.0},
                {"Gouache Paint Set + Kolinsky-Style Brushes", 64.0},
                {"Drawing Glove + Wooden Artist Manikin + Folio", 46.0},
            },
            {
                {"Pen Display / Drawing Tablet", 220.0},
                {"Professional Marker & Watercolor Studio Kit", 160.0},
                {"Portable Easel + Artist Supply Chest", 190.0},
            },
        },
        {
            "General / Cozy Workshop",
            {"gift", "cozy", "music", "fitness", "outdoors", "general"},
            {
                {"Fleece Sherpa Throw Blanket", 24.0},
                {"Scented Cedar / Vanilla Candle", 18.0},
                {"Insulated Stainless Water Bottle", 25.0},
                {"Pocket Multi-Tool", 22.0},
            },
            {
                {"Wireless Earbuds / Over-Ear Headphones", 75.0},
                {"Weighted Blanket (15 lb)", 62.0},
                {"Insulated Camp Mug + French Press", 52.0},
            },
            {
                {"Active Noise-Canceling Headphones", 220.0},
                {"Smartwatch / Fitness Tracker", 195.0},
                {"Cozy Lounge + Audio Gift Bundle", 250.0},
            },
        },
    };
    return catalog;
}

const TopicCatalog &FindBestCatalogForTopic(const std::string &topic, int fallbackIndex)
{
    const auto &cat = GetGiftCatalog();
    std::string lowerTopic = ToLowerCopy(topic);

    for (size_t i = 0; i < cat.size() - 1; i++)
    {
        for (int k = 0; k < 6; k++)
        {
            const char *kw = cat[i].keywords[k];
            if (kw && kw[0] != '\0' && lowerTopic.find(kw) != std::string::npos)
            {
                return cat[i];
            }
        }
    }

    size_t idx = (size_t)fallbackIndex % (cat.size() - 1);
    return cat[idx];
}

std::string PickGiftString(const std::vector<RealGiftItem> &pool, double cap, unsigned int seed, int slot)
{
    if (pool.empty())
    {
        return "North Pole Gift Card (" + FormatPrice(cap * 0.8) + ")";
    }

    std::vector<RealGiftItem> affordable;
    for (const auto &item : pool)
    {
        if (item.basePrice <= cap * 1.05)
        {
            affordable.push_back(item);
        }
    }

    const auto &source = affordable.empty() ? pool : affordable;
    size_t idx = (size_t)((seed >> (slot * 5)) % source.size());
    const RealGiftItem &chosen = source[idx];

    double displayPrice = chosen.basePrice;
    if (displayPrice > cap)
    {
        double scale = (slot == 0) ? 0.72 : (slot == 1) ? 0.85
                                                      : 0.95;
        displayPrice = cap * scale;
    }

    return chosen.name + " (" + FormatPrice(displayPrice) + ")";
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

    int offset = (int)(seed % topics.size());
    std::string t1 = topics[(0 + offset) % topics.size()];
    std::string t2 = topics[(1 + offset) % topics.size()];
    std::string t3 = topics[(2 + offset) % topics.size()];

    const TopicCatalog &cat1 = FindBestCatalogForTopic(t1, 0 + offset);
    const TopicCatalog &cat2 = FindBestCatalogForTopic(t2, 1 + offset);
    const TopicCatalog &cat3 = FindBestCatalogForTopic(t3, 2 + offset);

    auto pickForTier = [&](const TopicCatalog &c, int slot) -> std::string {
        if (cap <= 35.0)
            return PickGiftString(c.low, cap, seed, slot);
        if (cap <= 120.0)
            return PickGiftString(c.mid, cap, seed, slot);
        return PickGiftString(c.high, cap, seed, slot);
    };

    std::string g1 = pickForTier(cat1, 0);
    std::string g2 = pickForTier(cat2, 1);
    std::string g3 = pickForTier(cat3, 2);

    if (g2 == g1)
        g2 = PickGiftString(cat2.mid, cap, seed ^ 0x5555u, 1);
    if (g3 == g1 || g3 == g2)
        g3 = PickGiftString(cat3.low, cap, seed ^ 0xAAAAu, 2);

    const std::string gifts[3] = {g1, g2, g3};
    int winnerIdx = (int)((seed >> 13) % 3u);
    std::string pick = gifts[winnerIdx];

    std::string practical =
        "For " + who + " on a " + FormatPrice(cap) + " budget, " + g1 + " is a reliable, practical pick with real everyday use.";
    std::string sentimental =
        who + " is into " + t2 + ", and " + g2 + " feels thoughtful and personal right out of the wrapping.";
    std::string chaotic =
        "Skip the safe route for " + who + "—pair " + g1 + " with " + g3 + " and go all-in on " + t3 + "!";

    std::string reason;
    if (winnerIdx == 0)
    {
        reason = "Ho ho ho! Practical Elf's pick (" + pick + ") is spot-on for " + who + " within " + FormatPrice(cap) + "!";
    }
    else if (winnerIdx == 1)
    {
        reason = "Ho ho ho! Sentimental Elf's pick (" + pick + ") hits the holiday mark for " + who + "!";
    }
    else
    {
        reason = "Ho ho ho! Chaotic Elf had wild energy, so Santa's locking in " + pick + " for " + who + "!";
    }

    return "[GIFT1]" + g1 + "[/GIFT1]"
           "[GIFT2]" + g2 + "[/GIFT2]"
           "[GIFT3]" + g3 + "[/GIFT3]"
           "[PRACTICAL]" + practical + "[/PRACTICAL]"
           "[SENTIMENTAL]" + sentimental + "[/SENTIMENTAL]"
           "[CHAOTIC]" + chaotic + "[/CHAOTIC]"
           "[PICK]" + pick + "[/PICK]"
           "[REASON]" + reason + "[/REASON]";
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
        }, 600);
    }, payload.c_str());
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

void DrawThumbnailScenery(float time)
{
    // Left Workshop Christmas Tree + Wrapped Presents
    float cx = 148.0f;
    DrawRectangle((int)cx - 18, 436, 36, 42, Color{84, 46, 24, 255}); // Trunk

    Color pineDark = Color{18, 86, 42, 255};
    Color pineMid = Color{24, 112, 54, 255};
    DrawTriangle({cx, 225}, {cx - 98, 325}, {cx + 98, 325}, pineDark);
    DrawTriangle({cx, 275}, {cx - 112, 385}, {cx + 112, 385}, pineMid);
    DrawTriangle({cx, 330}, {cx - 126, 442}, {cx + 126, 442}, pineDark);

    // Golden star topper
    float starScale = 1.0f + 0.08f * sinf(time * 3.5f);
    DrawCircle((int)cx, 220, 14.0f * starScale, Fade(GOLD, 0.35f));
    DrawCircle((int)cx, 220, 8.0f * starScale, GOLD);

    // Tree ornaments & twinkling lights
    Vector2 treeBulbs[8] = {
        {cx - 35, 305}, {cx + 32, 298}, {cx - 58, 362}, {cx + 15, 355},
        {cx + 56, 368}, {cx - 76, 422}, {cx - 12, 415}, {cx + 68, 420}};
    Color bulbCols[4] = {RED, GOLD, SKYBLUE, PINK};
    for (int i = 0; i < 8; i++)
    {
        float tw = 0.65f + 0.35f * sinf(time * 4.2f + i * 1.1f);
        DrawCircle((int)treeBulbs[i].x, (int)treeBulbs[i].y, 6.5f, Fade(bulbCols[i % 4], tw));
    }

    // Wrapped gifts under the tree
    DrawRectangle(62, 446, 42, 30, RED);
    DrawRectangle(81, 446, 5, 30, GOLD);
    DrawRectangle(62, 459, 42, 5, GOLD);

    DrawRectangle(114, 452, 36, 24, SKYBLUE);
    DrawRectangle(130, 452, 4, 24, GOLD);

    DrawRectangle(160, 444, 48, 32, Color{150, 35, 95, 255});
    DrawRectangle(182, 444, 5, 32, GOLD);
    DrawRectangle(160, 458, 48, 5, GOLD);

    // Right Cozy Fireplace / Hearth Glow
    float hx = 1130.0f;
    DrawRectangle((int)hx - 95, 340, 190, 138, Color{78, 44, 28, 255});
    DrawRectangle((int)hx - 105, 330, 210, 14, Color{105, 58, 34, 255});
    DrawRectangleRounded({hx - 62, 372, 124, 106}, 0.25f, 8, Color{24, 14, 16, 255});

    float flick = sinf(time * 11.0f) * 5.0f;
    DrawTriangle({hx, 398 + flick * 0.4f}, {hx - 36, 468}, {hx + 36, 468}, ORANGE);
    DrawTriangle({hx, 418 - flick * 0.3f}, {hx - 22, 468}, {hx + 22, 468}, GOLD);
    DrawCircle((int)hx, 435, 58.0f + flick, Fade(ORANGE, 0.12f));
}

void DrawFestiveLightsAndOrnaments(float time)
{
    Vector2 stars[5] = {{110, 125}, {235, 115}, {145, 215}, {225, 225}, {170, 145}};
    for (int i = 0; i < 5; i++)
    {
        float pulse = 0.45f + 0.55f * fabsf(sinf(time * 3.0f + i * 1.3f));
        DrawCircleV(stars[i], 2.5f + pulse * 1.5f, Fade(GOLD, pulse));
    }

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

    DrawEllipse((int)p.x, (int)p.y + 45, 34, 42, tunicColor);
    DrawRectangle((int)p.x - 32, (int)p.y + 40, 64, 10, BLACK);
    DrawRectangleLines((int)p.x - 8, (int)p.y + 38, 16, 14, GOLD);

    DrawCircle((int)p.x, (int)p.y, 28, BEIGE);

    DrawTriangle({p.x - 26, p.y - 4}, {p.x - 42, p.y - 12}, {p.x - 26, p.y + 8}, BEIGE);
    DrawTriangle({p.x + 26, p.y - 4}, {p.x + 26, p.y + 8}, {p.x + 42, p.y - 12}, BEIGE);

    DrawTriangle({p.x - 30, p.y - 18}, {p.x + 30, p.y - 18}, {p.x + tilt * 60.0f, p.y - 68}, hatColor);
    DrawCircle((int)(p.x + tilt * 60.0f), (int)p.y - 68, 7, WHITE);

    if (type == 0)
    {
        DrawCircleLines((int)p.x - 10, (int)p.y - 2, 8, DARKBLUE);
        DrawCircleLines((int)p.x + 10, (int)p.y - 2, 8, DARKBLUE);
        DrawLine((int)p.x - 2, (int)p.y - 2, (int)p.x + 2, (int)p.y - 2, DARKBLUE);
        DrawRectangle((int)p.x + 25, (int)p.y + 20, 22, 28, BROWN);
        DrawRectangle((int)p.x + 28, (int)p.y + 23, 16, 22, RAYWHITE);
    }
    else if (type == 1)
    {
        DrawCircle((int)p.x - 14, (int)p.y + 6, 5, PINK);
        DrawCircle((int)p.x + 14, (int)p.y + 6, 5, PINK);
        DrawCircle((int)p.x - 10, (int)p.y - 3, 3, BLACK);
        DrawCircle((int)p.x + 10, (int)p.y - 3, 3, BLACK);
        DrawCircle((int)p.x, (int)p.y + 25, 8, RED);
    }
    else
    {
        DrawCircle((int)p.x - 10, (int)p.y - 3, 9, GOLD);
        DrawCircle((int)p.x - 10, (int)p.y - 3, 5, SKYBLUE);
        DrawCircle((int)p.x + 11, (int)p.y - 3, 12, DARKGRAY);
        DrawCircle((int)p.x + 11, (int)p.y - 3, 7, GREEN);
        DrawRectangle((int)p.x - 12, (int)p.y + 10, 24, 7, WHITE);
    }

    if (isSpeaking)
    {
        DrawCircleLines((int)pos.x, (int)pos.y + 92, 42 + sinf(time * 8.0f) * 3.0f, GOLD);
    }
}

void DrawSanta(Vector2 pos, bool isSpeaking, float time)
{
    float bounce = isSpeaking ? fabsf(sinf(time * 8.0f)) * 6.0f : 0.0f;
    Vector2 p = {pos.x, pos.y - bounce};

    DrawEllipse((int)p.x, (int)p.y + 55, 52, 50, RED);
    DrawRectangle((int)p.x - 8, (int)p.y + 15, 16, 85, WHITE);
    DrawRectangle((int)p.x - 50, (int)p.y + 55, 100, 14, BLACK);
    DrawRectangleLines((int)p.x - 12, (int)p.y + 52, 24, 20, GOLD);

    DrawCircle((int)p.x, (int)p.y, 32, BEIGE);
    DrawCircle((int)p.x, (int)p.y + 20, 34, WHITE);
    DrawCircle((int)p.x - 16, (int)p.y + 14, 16, WHITE);
    DrawCircle((int)p.x + 16, (int)p.y + 14, 16, WHITE);

    DrawCircle((int)p.x - 11, (int)p.y - 6, 3, BLACK);
    DrawCircle((int)p.x + 11, (int)p.y - 6, 3, BLACK);
    DrawCircle((int)p.x, (int)p.y + 2, 6, PINK);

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

    if (!g_showSavedDrawer)
    {
        if (g_state == STATE_INPUT)
        {
            if (IsKeyPressed(KEY_TAB))
                g_activeInput = (g_activeInput + 1) % 3;

            Rectangle rRecipient = {340, 212, 600, 44};
            Rectangle rInterests = {340, 300, 600, 44};
            Rectangle rBudget = {340, 388, 600, 44};
            Rectangle rButton = {460, 474, 360, 56};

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

    BeginDrawing();
    ClearBackground(Color{15, 23, 38, 255});

    Camera2D cam = {0};
    cam.zoom = 1.0f;
    if (g_shakeTimer > 0.0f)
    {
        cam.offset = {(float)GetRandomValue(-6, 6), (float)GetRandomValue(-6, 6)};
    }
    BeginMode2D(cam);

    DrawRectangle(0, 480, 1280, 240, Color{64, 34, 22, 255});
    DrawRectangle(0, 476, 1280, 6, Color{34, 142, 54, 255});

    if (g_state == STATE_INPUT)
    {
        DrawThumbnailScenery(g_time);
    }
    else
    {
        DrawRectangle(60, 80, 220, 180, Color{12, 18, 32, 255});
        DrawRectangleLinesEx({60, 80, 220, 180}, 8, Color{92, 52, 32, 255});
        DrawLine(170, 80, 170, 260, Color{92, 52, 32, 255});
        DrawLine(60, 170, 280, 170, Color{92, 52, 32, 255});
    }

    for (const auto &s : g_snow)
    {
        DrawCircleV(s.pos, s.radius, Fade(WHITE, 0.75f));
    }
    DrawFestiveLightsAndOrnaments(g_time);

    DrawText("SANTA'S WORKSHOP GIFT FINDER", 315, 28, 32, GOLD);
    DrawText("Elf Debate • Budget-Smart Picks • Saved Gift List", 425, 66, 17, LIGHTGRAY);

    bool hoverList = CheckCollisionPointRec(GetMousePosition(), rListToggle);
    DrawRectangleRounded(rListToggle, 0.2f, 8, hoverList ? Color{180, 35, 45, 255} : Color{135, 25, 35, 255});
    DrawRectangleRoundedLinesEx(rListToggle, 0.2f, 8, 1.5f, GOLD);
    DrawText(TextFormat("SAVED LIST (%d) [L]", (int)g_savedGifts.size()), 1060, 39, 16, WHITE);

    if (!g_statusBanner.empty())
    {
        DrawRectangleRounded({440, 92, 400, 28}, 0.2f, 6, Color{25, 75, 40, 235});
        DrawText(g_statusBanner.c_str(), 456, 98, 16, GOLD);
    }

    if (g_state == STATE_INPUT)
    {
        Rectangle card = {300, 146, 680, 416};
        DrawRectangleRounded(card, 0.05f, 12, Color{22, 16, 28, 225});
        DrawRectangleRoundedLinesEx(card, 0.05f, 12, 3.0f, GOLD);
        DrawRectangleRoundedLinesEx({card.x + 6, card.y + 6, card.width - 12, card.height - 12}, 0.05f, 12, 1.5f, Fade(RED, 0.75f));

        DrawText("NORTH POLE GIFT DESK", 518, 160, 18, SKYBLUE);

        DrawInputBox({340, 212, 600, 44}, "Recipient Name:", g_recipient, g_activeInput == 0);
        DrawInputBox({340, 300, 600, 44}, "Recipient Interests:", g_interests, g_activeInput == 1);
        DrawInputBox({340, 388, 600, 44}, "Target Budget:", g_budget, g_activeInput == 2);

        Rectangle rButton = {460, 474, 360, 56};
        bool hover = CheckCollisionPointRec(GetMousePosition(), rButton);
        DrawRectangleRounded(rButton, 0.2f, 10, hover ? Color{220, 42, 52, 255} : Color{165, 28, 38, 255});
        DrawRectangleRoundedLinesEx(rButton, 0.2f, 10, 2.5f, GOLD);
        DrawText("SUMMON THE ELVES!", 515, 490, 23, WHITE);

        if (g_result.error)
        {
            DrawText(g_result.santaReason.c_str(), 340, 538, 16, ORANGE);
        }
    }
    else if (g_state == STATE_THINKING)
    {
        DrawElfCharacter(0, {420, 360}, true, g_time);
        DrawElfCharacter(1, {640, 360}, true, g_time + 1.0f);
        DrawElfCharacter(2, {860, 360}, true, g_time + 2.0f);

        const char *dots = ((int)(g_time * 3) % 3 == 0) ? "." : ((int)(g_time * 3) % 3 == 1) ? ".."
                                                                                             : "...";
        DrawText(TextFormat("Consulting the Naughty/Nice Ledger & Brainstorming Gifts%s", dots), 340, 510, 22, GOLD);
    }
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

        DrawElfCharacter(0, {220, 330}, g_debateStage == 1, g_time);
        DrawText("Practical Elf", 162, 435, 18, LIME);

        DrawElfCharacter(1, {500, 330}, g_debateStage == 2, g_time);
        DrawText("Sentimental Elf", 432, 435, 18, PINK);

        DrawElfCharacter(2, {780, 330}, g_debateStage == 3, g_time);
        DrawText("Chaotic Elf", 732, 435, 18, ORANGE);

        DrawSanta({1080, 320}, g_debateStage == 4, g_time);
        DrawText("Santa Claus", 1028, 435, 18, GOLD);

        Rectangle dialogueBox = {70, 480, 1140, 195};
        DrawRectangleRounded(dialogueBox, 0.06f, 10, Color{24, 16, 22, 245});
        DrawRectangleRoundedLinesEx(dialogueBox, 0.06f, 10, 2.5f, GOLD);

        std::string speaker = "";
        std::string body = "";
        Color speakerColor = GOLD;

        if (g_debateStage == 0)
        {
            speaker = "WORKSHOP ANNOUNCER";
            body = "The elves have picked three real gift ideas! Click NEXT (or press SPACE) to hear the elves debate them.";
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



