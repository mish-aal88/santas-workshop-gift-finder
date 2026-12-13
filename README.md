# Santa's Workshop Gift Finder

A local, interactive C++20 and `raylib` desktop GUI that suggests budget- and interest-aware holiday gifts, stages a debate between three workshop elves, reveals Santa's final pick, and lets you save picks for multiple recipients.

No API keys, internet connection, or external services are required to run it.

## Features & Controls
- **Input Screen:** Enter recipient name, interests, and budget (`Tab` to cycle fields, `Enter` or click **SUMMON THE ELVES!** to start).
- **Elf Debate & Santa's Verdict:** Step through the **Practical Elf**, **Sentimental Elf**, **Chaotic Elf**, and **Santa Claus** using `Space`, `Enter`, or the **NEXT** button.
- **Re-Roll & Save:** Press `R` (or click **ASK AGAIN**) for fresh suggestions, and press `S` (or click **SAVE**) on the verdict screen to store Santa's pick.
- **Saved Gift List:** Press `L` (or click **SAVED LIST**) at any time to view or remove saved gifts.

## Build and Run (Linux)

From the project root directory (assuming `raylib` is located in `./raylib` with `raylib/src/libraylib.a` built):

```bash
g++ -g main.cpp -Iraylib/src raylib/src/libraylib.a -lGL -lm -lpthread -ldl -lX11 -o main
./main
