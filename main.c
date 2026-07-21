/*******************************************************************************************
 * Word Guessing Game - Raylib (Clean single-file rewrite)
 * - Rounds selectable only: 3,4,5,6
 * - Words-per-round = current round number (i.e. Round 3 => 3 words)
 * - Unique words across game (no repeats)
 * - Difficulty reveals implemented
 * - Hint cost = -1 point (reveals one letter)
 * - Wrong guess cost = -1 point, completing word = +5 points
 * - Wrong attempts allowed = 5
 *
 * Compile:
 *   gcc main.c -o app -lraylib -lopengl32 -lgdi32 -lwinmm
 *
 *******************************************************************************************/

#include "raylib.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include<math.h>
#include <ctype.h>
#include <stdbool.h>

#define WIN_W 1280
#define WIN_H 800

#define MAX_ROUND_WORDS 20
#define MAX_WORD_LEN 64
#define MAX_CONFETTI 180

// ========== Forward prototypes ==========
static void SetupCategoryList(int cat);
static void PrepareRound(void);
static void ChooseUniqueWordsForRound(int wordsNeeded);
static void LoadCurrentWordFromRound(void);
static void PrepareHiddenWord(const char *word);
static int RevealLetterAndCountNew(char ch);
static bool IsWordComplete(void);
static bool UseHint(void);
static void RevealByDifficulty(void);
static Color randomBrightColor(void);
static void StartConfetti(void);
static bool UpdateConfetti(float dt);
static void DrawBoldText(Font font, const char *txt, Vector2 pos, float fontSize, float spacing, Color color);
static void DrawBoxedText(Font font, const char *txt, Rectangle r, float fontSize, Color textColor, Color boxColor, Color borderColor);
static void DrawHomeButton(Rectangle r, Color borderColor, Color fillColor);
static void DrawRightStats(void);

// ========== Data / Enums ==========
typedef enum { S_MENU_ROUNDS, S_CATEGORY, S_ROUND_INFO, S_DIFFICULTY, S_PLAYING, S_ROUND_END, S_CONFETTI, S_GAME_END } State;
typedef enum { DIFF_EASY, DIFF_MEDIUM, DIFF_HARD } Difficulty;
typedef enum { CAT_ANIMALS, CAT_COUNTRIES, CAT_FRUITS, CAT_MOVIES } Category;

typedef struct { Vector2 pos; Vector2 vel; float size; Color col; float life; } ConfettiParticle;

// ========== Word lists (you can extend) ==========
static const char *animals[] = {
    "tiger","lion","zebra","rhino","panda","wolf","bear","donkey","rabbit","monkey",
    "sheep","frog","whale","seal","owl","snake","badger","cougar","elephant","giraffe",
    "cheetah","capybara","alligator","dolphin","penguin","turtle","octopus","kangaroo","gorilla","squirrel"
};

static const char *fruits[] = {
    "apple","banana","mango","orange","papaya","grapes","cherry","peach","plum","melon",
    "kiwi","lemon","lime","pear","grapefruit","pineapple","strawberry","blueberry","raspberry","coconut"
};

static const char *countries[] = {
    "pakistan","india","china","brazil","canada","turkey","germany","france","japan","egypt",
    "argentina","australia","belgium","colombia","denmark","finland","hungary","indonesia","ireland","italy"
};

static const char *movies[] = {
    "avatar","inception","gladiator","titanic","godfather","interstellar","joker","frozen","dune","moana",
    "matrix","twilight","annabelle","ouija","sinister","conjuring","insidious","exorcist","prestige","alien"
};

// ========== Globals ==========
static State state = S_MENU_ROUNDS;
static Difficulty difficulty = DIFF_MEDIUM;
static Category category = CAT_ANIMALS;

static int chosenRounds = 3;         // selected number of rounds (3-6 only)
static int currentRound = 1;         // which round we are playing (1..chosenRounds)
static int roundsWon = 0;

static char chosenWord[MAX_WORD_LEN];    // current active word (lowercase)
static char displayWord[MAX_WORD_LEN];   // what's shown to player ('_' or letters)
static bool usedLetters[26];
static int wrongAttempts = 0;
static const int maxWrongAllowed = 5;    // user requested: 5
static bool hintUsed = false;
static int totalScore = 0;
static bool lastRoundWon = false;
static bool wordCompletePause = false;
static double wordCompletePauseStart = 0.0;
static bool pendingRoundWin = false;

// Round multi-word support
static char roundWords[MAX_ROUND_WORDS][MAX_WORD_LEN];
static int wordsThisRound = 0;       // number of words in current round ( = currentRound)
static int currentWordIndex = 0;     // index in roundWords[]

// Track globally used indices (to prevent repeating words across rounds)
static bool globalUsedIndices[512];  // safe upper bound

// Category current list pointer and count
static const char **currentCatList = NULL;
static int currentCatCount = 0;

// Confetti
static ConfettiParticle confetti[MAX_CONFETTI];
static double confettiStart = 0.0;
static bool confettiRunning = false;

// Textures / Font
static Texture2D texHint = {0};
static Texture2D texBg   = {0};
static Texture2D texStart = {0};
static Font gameFont     = {0};

// ========== Helper drawing ==========
static void DrawBoldText(Font font, const char *txt, Vector2 pos, float fontSize, float spacing, Color color) {
    DrawTextEx(font, txt, (Vector2){pos.x-1, pos.y-1}, fontSize, spacing, (Color){0,0,0,200});
    DrawTextEx(font, txt, pos, fontSize, spacing, color);
}

static void DrawBoxedText(Font font, const char *txt, Rectangle r, float fontSize, Color textColor, Color boxColor, Color borderColor) {
    DrawRectangleRec(r, boxColor);
    DrawRectangleLinesEx(r, 2, borderColor);
    Vector2 size = MeasureTextEx(font, txt, (int)fontSize, 1);
    Vector2 p = { r.x + (r.width - size.x)/2.0f, r.y + (r.height - size.y)/2.0f };
    DrawTextEx(font, txt, p, fontSize, 1.0f, textColor);
}

static void DrawHomeButton(Rectangle r, Color borderColor, Color fillColor) {
    DrawRectangleRec(r, fillColor);
    DrawRectangleLinesEx(r, 2, borderColor);
    // little house icon
    Vector2 p1 = { r.x + r.width*0.2f, r.y + r.height*0.6f };
    Vector2 p2 = { r.x + r.width*0.8f, r.y + r.height*0.6f };
    Vector2 p3 = { r.x + r.width*0.5f, r.y + r.height*0.25f };
    DrawTriangle(p1,p2,p3,borderColor);
}

// Right-side stats
static void DrawRightStats(void) {
    const int x = WIN_W - 260;
    const int y = 28;
    const float fs = 20.0f;
     int displayRound = (currentRound > chosenRounds) ? chosenRounds : currentRound;
    DrawTextEx(gameFont, TextFormat("Round: %d/%d", currentRound, chosenRounds), (Vector2){x, y}, fs, 1.0f, BLACK);
    DrawTextEx(gameFont, TextFormat("Score: %d", totalScore), (Vector2){x, y + 34}, fs, 1.0f, BLACK);
    DrawTextEx(gameFont, TextFormat("Lives: %d", maxWrongAllowed - wrongAttempts), (Vector2){x, y + 68}, fs, 1.0f, BLACK);
}

// ========== Utility functions ==========
static void ToLowerCaseInPlace(char *s) {
    for (int i = 0; s[i]; ++i) s[i] = (char)tolower((unsigned char)s[i]);
}

// Prepare the category list pointer
static void SetupCategoryList(int cat) {
    switch (cat) {
        case CAT_ANIMALS:
            currentCatList = animals;
            currentCatCount = sizeof(animals)/sizeof(animals[0]);
            break;
        case CAT_COUNTRIES:
            currentCatList = countries;
            currentCatCount = sizeof(countries)/sizeof(countries[0]);
            break;
        case CAT_FRUITS:
            currentCatList = fruits;
            currentCatCount = sizeof(fruits)/sizeof(fruits[0]);
            break;
        case CAT_MOVIES:
            currentCatList = movies;
            currentCatCount = sizeof(movies)/sizeof(movies[0]);
            break;
        default:
            currentCatList = animals;
            currentCatCount = sizeof(animals)/sizeof(animals[0]);
            break;
    }
}

// Choose unique words for this round (wordsNeeded = wordsThisRound)
// Uses currentCatList & globalUsedIndices to avoid repeats across rounds.
// If not enough unused words remain, it will reuse from pool (but tries to avoid).
static void ChooseUniqueWordsForRound(int wordsNeeded) {
    // clear previous
    for (int i = 0; i < MAX_ROUND_WORDS; ++i) roundWords[i][0] = '\0';

    if (wordsNeeded <= 0) { wordsThisRound = 0; return; }
    if (wordsNeeded > MAX_ROUND_WORDS) wordsNeeded = MAX_ROUND_WORDS;

    int chosen = 0;
    int attempts = 0;
    // simple random selection trying to avoid already-used indices
    while (chosen < wordsNeeded && attempts < 10000) {
        int idx = rand() % currentCatCount;
        if (!globalUsedIndices[idx]) {
            // take it
            strncpy(roundWords[chosen], currentCatList[idx], MAX_WORD_LEN-1);
            roundWords[chosen][MAX_WORD_LEN-1] = '\0';
            globalUsedIndices[idx] = true;
            chosen++;
        }
        attempts++;
        // if too many attempts (pool small or many used), allow reuse:
        if (attempts > 2000 && chosen < wordsNeeded) {
            // allow reuse: find any index and accept (but ensure not an empty string)
            for (int i = 0; i < currentCatCount && chosen < wordsNeeded; ++i) {
                // copy if not already selected this round
                bool alreadyInRound = false;
                for (int r = 0; r < chosen; ++r) if (strcmp(roundWords[r], currentCatList[i]) == 0) { alreadyInRound = true; break; }
                if (!alreadyInRound) {
                    strncpy(roundWords[chosen], currentCatList[i], MAX_WORD_LEN-1);
                    roundWords[chosen][MAX_WORD_LEN-1] = '\0';
                    // mark used (even if previously used)
                    globalUsedIndices[i] = true;
                    chosen++;
                }
            }
            break;
        }
    }

    // fallback: if still missing, fill from start of list (ensures we always have requested count)
    for (int i = 0, j = 0; chosen < wordsNeeded && i < currentCatCount; ++i) {
        // ensure not already present in round
        bool present = false;
        for (int r = 0; r < chosen; ++r) if (strcmp(roundWords[r], currentCatList[i]) == 0) { present = true; break; }
        if (!present) {
            strncpy(roundWords[chosen], currentCatList[i], MAX_WORD_LEN-1);
            roundWords[chosen][MAX_WORD_LEN-1] = '\0';
            chosen++;
        }
        j++;
        if (j > currentCatCount*2) break;
    }

    wordsThisRound = chosen;
}

// Prepare a hidden representation for a word (fill displayWord with '_' for letters, keep spaces/punct)
static void PrepareHiddenWord(const char *word) {
    // chosenWord already set (lowercase). Create displayWord.
    int L = (int)strlen(chosenWord);
    for (int i = 0; i < L && i < MAX_WORD_LEN-1; ++i) {
        if (chosenWord[i] >= 'a' && chosenWord[i] <= 'z') displayWord[i] = '_';
        else displayWord[i] = chosenWord[i]; // keep non-letter (spaces, hyphens) visible
    }
    displayWord[L] = '\0';

    // reset usedLetters
    for (int i = 0; i < 26; ++i) usedLetters[i] = false;
    hintUsed = false;
    wrongAttempts = 0;

    // reveal letters according to selected difficulty
    RevealByDifficulty();
}

// Reveal letters based on difficulty:
// - EASY: reveal first and last alphabetic letters (all their occurrences)
// - MEDIUM: reveal positions 2 and 4 (1-based), if exist (we use 0-based positions 1 and 3)
// - HARD: reveal only the first alphabetic letter
static void RevealByDifficulty(void) {
    int len = (int)strlen(chosenWord);
    if (len == 0) return;
    if (difficulty == DIFF_EASY) {
        int first = -1, last = -1;
        for (int i = 0; i < len; ++i) if (chosenWord[i] >= 'a' && chosenWord[i] <= 'z') { first = i; break; }
        for (int i = len-1; i >= 0; --i) if (chosenWord[i] >= 'a' && chosenWord[i] <= 'z') { last = i; break; }
        if (first != -1) {
            char c = chosenWord[first];
            for (int i = 0; i < len; ++i) if (chosenWord[i] == c) displayWord[i] = c;
            usedLetters[c - 'a'] = true;
        }
        if (last != -1 && last != first) {
            char c = chosenWord[last];
            for (int i = 0; i < len; ++i) if (chosenWord[i] == c) displayWord[i] = c;
            usedLetters[c - 'a'] = true;
        }
    } else if (difficulty == DIFF_MEDIUM) {
        int pos1 = 1, pos2 = 3;
        if (pos1 < len && chosenWord[pos1] >= 'a' && chosenWord[pos1] <= 'z') {
            char c = chosenWord[pos1];
            for (int i = 0; i < len; ++i) if (chosenWord[i] == c) displayWord[i] = c;
            usedLetters[c - 'a'] = true;
        }
        if (pos2 < len && chosenWord[pos2] >= 'a' && chosenWord[pos2] <= 'z') {
            char c = chosenWord[pos2];
            for (int i = 0; i < len; ++i) if (chosenWord[i] == c) displayWord[i] = c;
            usedLetters[c - 'a'] = true;
        }
    } else {
        // Hard: show only first alphabetic letter
        for (int i = 0; i < len; ++i) {
            if (chosenWord[i] >= 'a' && chosenWord[i] <= 'z') {
                char c = chosenWord[i];
                for (int j = 0; j < len; ++j) if (chosenWord[j] == c) displayWord[j] = c;
                usedLetters[c - 'a'] = true;
                break;
            }
        }
    }
}

// Reveal a letter 'ch' in chosenWord, returns number of new letters revealed
static int RevealLetterAndCountNew(char ch) {
    int count = 0;
    int len = (int)strlen(chosenWord);
    for (int i = 0; i < len; ++i) {
        if (chosenWord[i] == ch && displayWord[i] == '_') {
            displayWord[i] = ch;
            count++;
        }
    }
    return count;
}

static bool IsWordComplete(void) {
    for (int i = 0; displayWord[i]; ++i) {
        if (displayWord[i] == '_') return false;
    }
    return true;
}

// Hint: reveal first unrevealed letter (and all its occurrences). returns true if used.
static bool UseHint(void) {
    for (int i = 0; chosenWord[i]; ++i) {
        if (displayWord[i] == '_') {
            char reveal = chosenWord[i];
            for (int j = 0; chosenWord[j]; ++j) if (chosenWord[j] == reveal) displayWord[j] = reveal;
            if (reveal >= 'a' && reveal <= 'z') usedLetters[reveal - 'a'] = true;
            return true;
        }
    }
    return false;
}

// Load current word from roundWords[currentWordIndex] into chosenWord and prepare display
static void LoadCurrentWordFromRound(void) {
    // Copy and lower-case the selected string
    strncpy(chosenWord, roundWords[currentWordIndex], MAX_WORD_LEN-1);
    chosenWord[MAX_WORD_LEN-1] = '\0';
    ToLowerCaseInPlace(chosenWord);
    PrepareHiddenWord(chosenWord);
}

// PrepareRound: pick wordsThisRound = currentRound, then fill roundWords[], and start with first word
static void PrepareRound(void) {
    // Round words count equals currentRound (but cap to MAX_ROUND_WORDS)
    wordsThisRound = currentRound;
    if (wordsThisRound < 1) wordsThisRound = 1;
    if (wordsThisRound > MAX_ROUND_WORDS) wordsThisRound = MAX_ROUND_WORDS;

    // Clear roundWords
    for (int i = 0; i < MAX_ROUND_WORDS; ++i) roundWords[i][0] = '\0';

    // Choose unique words
    ChooseUniqueWordsForRound(wordsThisRound);

    currentWordIndex = 0;
    wrongAttempts = 0;
    hintUsed = false;
    roundWords[wordsThisRound][0] = '\0';

    // Load first word into chosenWord and prepare hidden
    if (wordsThisRound > 0) LoadCurrentWordFromRound();
    else chosenWord[0] = displayWord[0] = '\0';
}

// ========== Confetti helpers ==========
static Color randomBrightColor(void) {
    Color arr[] = { RED, ORANGE, YELLOW, GREEN, BLUE, VIOLET, PINK, GOLD };
    return arr[rand() % (sizeof(arr)/sizeof(arr[0]))];
}
static void StartConfetti(void) {
    confettiRunning = true;
    confettiStart = GetTime();
    for (int i = 0; i < MAX_CONFETTI; ++i) {
        confetti[i].pos.x = (float)(rand() % WIN_W);
        confetti[i].pos.y = (float)(- (rand() % 300));
        confetti[i].vel.x = (float)((rand() % 200 - 100) / 100.0f) * 120.0f;
        confetti[i].vel.y = (float)(50 + rand() % 200);
        confetti[i].size = (float)(3 + rand() % 6);
        confetti[i].col = randomBrightColor();
        confetti[i].life = 3.0f + (rand() % 100) / 100.0f;
    }
}
static bool UpdateConfetti(float dt) {
    bool any = false;
    for (int i = 0; i < MAX_CONFETTI; ++i) {
        if (confetti[i].life > 0) {
            confetti[i].pos.x += confetti[i].vel.x * dt;
            confetti[i].pos.y += confetti[i].vel.y * dt;
            confetti[i].vel.y += 300.0f * dt;
            confetti[i].life -= dt;
            if (confetti[i].life > 0) any = true;
        }
    }
    if (GetTime() - confettiStart > 4.0) return false;
    return any;
}

// ========== Main ==========
int main(void) {
    srand((unsigned)time(NULL));
    InitWindow(WIN_W, WIN_H, "Word Guessing Game");
    SetTargetFPS(60);

    // asset paths (adjust filenames if needed)
    const char *PATH_HINT = "assets/bulb.png";
    const char *PATH_BG = "assets/background.png";
    const char *PATH_FONT = "assets/font.ttf";
    const char *PATH_START = "assets/start_button.png";

    bool haveHint = FileExists(PATH_HINT);
    bool haveBg = FileExists(PATH_BG);
    bool haveFont = FileExists(PATH_FONT);
    bool haveStart = FileExists(PATH_START);

    if (haveHint) texHint = LoadTexture(PATH_HINT);
    if (haveBg) texBg = LoadTexture(PATH_BG);
    if (haveStart) texStart = LoadTexture(PATH_START);
    if (haveFont) gameFont = LoadFontEx(PATH_FONT, 64, 0, 0);
    else gameFont = GetFontDefault();

    // Colors
    const Color AZURE_BG = (Color){240,255,255,255};
    const Color PANEL_GREY = (Color){220,220,220,255};
    const Color TILE_GREY = (Color){200,200,200,255};
    const Color TILE_DISABLED = (Color){160,160,160,255};
    const Color WORD_BG = (Color){250,250,250,255};
    const Color BLACK_BORDER = BLACK;
    const Color BULB_YELLOW = (Color){255,220,50,255};

    // initialize global used flags
    memset(globalUsedIndices, 0, sizeof(globalUsedIndices));

    // prepare default category list
    SetupCategoryList(category);

    // initial selections
    chosenRounds = 3; currentRound = 1; roundsWon = 0; totalScore = 0;

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        Vector2 mouse = GetMousePosition();
        bool mousePressed = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);

        // Home btn
        Rectangle homeBtn = {18, 12, 56, 44};
        bool homeHover = CheckCollisionPointRec(mouse, homeBtn);

        // Keyboard input (A..Z)
      // Keyboard input (A..Z)
        if (state == S_PLAYING && !wordCompletePause) {
            int chIn;
            while ((chIn = GetCharPressed()) > 0) {
                char ch = (char)chIn;
                if (isalpha((unsigned char)ch)) {
                    ch = (char)tolower((unsigned char)ch);
                    int idx = ch - 'a';
                    if (idx >= 0 && idx < 26 && !usedLetters[idx]) {
                        usedLetters[idx] = true;
                        int newly = RevealLetterAndCountNew(ch);
                        if (newly > 0) {
                            // correct
                        } else {
                            wrongAttempts++;
                            totalScore -= 1;
                        }
                        if (wrongAttempts >= maxWrongAllowed) {
                            // reveal full word for the lost state
                            for (int i = 0; chosenWord[i]; ++i) if (displayWord[i] == '_') displayWord[i] = chosenWord[i];
                            lastRoundWon = false;
                            state = S_ROUND_END;
                        } else if (IsWordComplete()) {
                            totalScore += 5;
                            wordCompletePause = true;
                            wordCompletePauseStart = GetTime();
                            pendingRoundWin = (currentWordIndex + 1 >= wordsThisRound);
                        }
                    }
                }
            }
        }

        // ---------- STATES ----------
        if (state == S_MENU_ROUNDS) {
            BeginDrawing();
            ClearBackground(AZURE_BG);
            if (texBg.id != 0) DrawTexturePro(texBg, (Rectangle){0,0,(float)texBg.width,(float)texBg.height}, (Rectangle){0,0,(float)WIN_W,(float)WIN_H}, (Vector2){0,0}, 0.0f, WHITE);

            DrawHomeButton(homeBtn, BLACK_BORDER, PANEL_GREY);
            if (mousePressed && homeHover) {
                totalScore = 0; roundsWon = 0; currentRound = 1; chosenRounds = 3;
                memset(globalUsedIndices, 0, sizeof(globalUsedIndices));
            }

            const char *title = "WORD GUESSING GAME";
            float titleSize = 46.0f;
            Vector2 titleSz = MeasureTextEx(gameFont, title, (int)titleSize, 1);
            DrawBoldText(gameFont, title, (Vector2){ (WIN_W - titleSz.x)/2, 48 }, titleSize, 1.0f, BLACK);

            // show only 3..6 rounds options
            int options[] = {3,4,5,6};
            int rows = 4;
            float btnW = 260, btnH = 64;
            float spacing = 16;
            float totalHeight = rows * btnH + (rows - 1) * spacing;
            float startY = (WIN_H - totalHeight) / 2.0f;
            float centerX = WIN_W * 0.5f - btnW * 0.5f;
            for (int i = 0; i < rows; ++i) {
                Rectangle r = { centerX, startY + i*(btnH + spacing), btnW, btnH };
                char lbl[32]; snprintf(lbl, sizeof(lbl), "%d Rounds", options[i]);
                DrawBoxedText(gameFont, lbl, r, 26.0f, BLACK, PANEL_GREY, BLACK_BORDER);
                if (mousePressed && CheckCollisionPointRec(mouse, r)) {
                    chosenRounds = options[i];
                    currentRound = 1;
                    roundsWon = 0;
                    // fresh word pool
                    memset(globalUsedIndices, 0, sizeof(globalUsedIndices));
                    state = S_CATEGORY;
                }
            }

            // tip
            const char *tipTxt = "Choose number of rounds (3..6). Each round shows N words.";
            Vector2 tipSz = MeasureTextEx(gameFont, tipTxt, 18, 1);
            Rectangle tipBg = { (WIN_W - tipSz.x - 28)/2, WIN_H - 98, tipSz.x + 28, tipSz.y + 18 };
            DrawRectangleRec(tipBg, (Color){230,230,250,230});
            DrawRectangleLinesEx(tipBg, 2, BLACK);
            DrawBoldText(gameFont, tipTxt, (Vector2){ tipBg.x + 12, tipBg.y + 6 }, 18.0f, 1.0f, BLACK);

            DrawRightStats();
            EndDrawing();
            continue;
        }

        if (state == S_CATEGORY) {
            BeginDrawing();
            ClearBackground(AZURE_BG);
            if (texBg.id != 0) DrawTexturePro(texBg, (Rectangle){0,0,(float)texBg.width,(float)texBg.height}, (Rectangle){0,0,(float)WIN_W,(float)WIN_H}, (Vector2){0,0}, 0.0f, WHITE);

            DrawHomeButton(homeBtn, BLACK_BORDER, PANEL_GREY);
            if (mousePressed && homeHover) { state = S_MENU_ROUNDS; continue; }

            const char *heading = "Select Category";
            Vector2 hSz = MeasureTextEx(gameFont, heading, 40, 1);
            DrawBoldText(gameFont, heading, (Vector2){ (WIN_W-hSz.x)/2, 44 }, 40, 1, BLACK);

            float btnW = 340, btnH = 78;
            float gridX = (WIN_W - (btnW*2 + 48))/2;
            float gridY = 160;

            Rectangle ra = { gridX, gridY, btnW, btnH };
            Rectangle rc = { gridX + btnW + 48, gridY, btnW, btnH };
            Rectangle rf = { gridX, gridY + btnH + 28, btnW, btnH };
            Rectangle rm = { gridX + btnW + 48, gridY + btnH + 28, btnW, btnH };

            DrawBoxedText(gameFont, "Animals", ra, 28.0f, BLACK, PANEL_GREY, BLACK_BORDER);
            DrawBoxedText(gameFont, "Countries", rc, 28.0f, BLACK, PANEL_GREY, BLACK_BORDER);
            DrawBoxedText(gameFont, "Fruits", rf, 28.0f, BLACK, PANEL_GREY, BLACK_BORDER);
            DrawBoxedText(gameFont, "Movies", rm, 28.0f, BLACK, PANEL_GREY, BLACK_BORDER);

            if (mousePressed) {
                if (CheckCollisionPointRec(mouse, ra)) { category = CAT_ANIMALS; SetupCategoryList(category); state = S_ROUND_INFO; }
                if (CheckCollisionPointRec(mouse, rc)) { category = CAT_COUNTRIES; SetupCategoryList(category); state = S_ROUND_INFO; }
                if (CheckCollisionPointRec(mouse, rf)) { category = CAT_FRUITS; SetupCategoryList(category); state = S_ROUND_INFO; }
                if (CheckCollisionPointRec(mouse, rm)) { category = CAT_MOVIES; SetupCategoryList(category); state = S_ROUND_INFO; }
            }

            DrawRightStats();
            EndDrawing();
            continue;
        }

        if (state == S_ROUND_INFO) {
            BeginDrawing();
            ClearBackground(AZURE_BG);
            if (texBg.id != 0) DrawTexturePro(texBg, (Rectangle){0,0,(float)texBg.width,(float)texBg.height}, (Rectangle){0,0,(float)WIN_W,(float)WIN_H}, (Vector2){0,0}, 0.0f, WHITE);

            DrawHomeButton(homeBtn, BLACK_BORDER, PANEL_GREY);
            if (mousePressed && homeHover) { state = S_MENU_ROUNDS; continue; }

            const char *infoTitle = "Round Info";
            Vector2 infoTitleSz = MeasureTextEx(gameFont, infoTitle, 36, 1);
            DrawBoldText(gameFont, infoTitle, (Vector2){ (WIN_W - infoTitleSz.x)/2, 120 }, 36, 1.0f, BLACK);

            Rectangle infoBox = { (WIN_W - 700)/2, 200, 700, 240 };
            DrawRectangleRec(infoBox, (Color){245,245,245,230});
            DrawRectangleLinesEx(infoBox, 3, BLACK_BORDER);

            char buf1[64], buf2[64], buf3[64];
            snprintf(buf1, sizeof(buf1), "Rounds Selected: %d", chosenRounds);
            snprintf(buf2, sizeof(buf2), "Score: %d", totalScore);
            snprintf(buf3, sizeof(buf3), "Lives per word: %d", maxWrongAllowed);

            Vector2 s1 = MeasureTextEx(gameFont, buf1, 28, 1);
            float colX = infoBox.x + (infoBox.width - s1.x)/2.0f;
            DrawTextEx(gameFont, buf1, (Vector2){colX, infoBox.y + 28}, 28, 1, BLACK);
            DrawTextEx(gameFont, buf2, (Vector2){colX, infoBox.y + 28 + 48}, 28, 1, BLACK);
            DrawTextEx(gameFont, buf3, (Vector2){colX, infoBox.y + 28 + 96}, 28, 1, BLACK);

            Rectangle startRect = { (WIN_W - 300)/2, infoBox.y + infoBox.height + 22, 300, 90 };
            if (texStart.id != 0) {
                float scale = fminf(startRect.width / (float)texStart.width, startRect.height / (float)texStart.height);
                Vector2 pos = { startRect.x + (startRect.width - texStart.width*scale)/2.0f, startRect.y + (startRect.height - texStart.height*scale)/2.0f };
                DrawTextureEx(texStart, pos, 0.0f, scale, WHITE);
                DrawRectangleLinesEx(startRect, 2, BLACK_BORDER);
            } else {
                DrawBoxedText(gameFont, "START", startRect, 32, BLACK, (Color){200,220,255,255}, BLACK_BORDER);
            }

            if (mousePressed && CheckCollisionPointRec(mouse, startRect)) {
                // reset per-game flags but keep score is currently kept (user requested to keep same)
                currentRound = 1;
                roundsWon = 0;
                // fresh pool for unique words
                memset(globalUsedIndices, 0, sizeof(globalUsedIndices));
                state = S_DIFFICULTY;
            }

            DrawRightStats();
            EndDrawing();
            continue;
        }

        if (state == S_DIFFICULTY) {
            BeginDrawing();
            ClearBackground(AZURE_BG);
            if (texBg.id != 0) DrawTexturePro(texBg, (Rectangle){0,0,(float)texBg.width,(float)texBg.height}, (Rectangle){0,0,(float)WIN_W,(float)WIN_H}, (Vector2){0,0}, 0.0f, WHITE);

            DrawHomeButton(homeBtn, BLACK_BORDER, PANEL_GREY);
            if (mousePressed && homeHover) { state = S_MENU_ROUNDS; continue; }

            const char *heading = "Select Difficulty";
            Vector2 hSz = MeasureTextEx(gameFont, heading, 40, 1);
            DrawBoldText(gameFont, heading, (Vector2){ (WIN_W-hSz.x)/2, 44 }, 40, 1, BLACK);

            float btnW = 340, btnH = 78;
            float startX = (WIN_W - (btnW*3 + 48*2))/2;
            float y = 170;
            Rectangle re1 = { startX, y, btnW, btnH };
            Rectangle re2 = { startX + (btnW + 48), y, btnW, btnH };
            Rectangle re3 = { startX + 2*(btnW + 48), y, btnW, btnH };

            DrawBoxedText(gameFont, "Easy", re1, 28.0f, BLACK, PANEL_GREY, BLACK_BORDER);
            DrawBoxedText(gameFont, "Medium", re2, 28.0f, BLACK, PANEL_GREY, BLACK_BORDER);
            DrawBoxedText(gameFont, "Hard", re3, 28.0f, BLACK, PANEL_GREY, BLACK_BORDER);

            DrawTextEx(gameFont, "Hint costs -1 point. Word completion gives +5 points. Wrong guess = -1.", (Vector2){ (WIN_W - 760)/2, y + 110 }, 18.0f, 1.0f, BLACK);

            if (mousePressed) {
                if (CheckCollisionPointRec(mouse, re1)) { difficulty = DIFF_EASY; PrepareRound(); state = S_PLAYING; }
                if (CheckCollisionPointRec(mouse, re2)) { difficulty = DIFF_MEDIUM; PrepareRound(); state = S_PLAYING; }
                if (CheckCollisionPointRec(mouse, re3)) { difficulty = DIFF_HARD; PrepareRound(); state = S_PLAYING; }
            }

            DrawRightStats();
            EndDrawing();
            continue;
        }

        if (state == S_PLAYING) {
            BeginDrawing();
            ClearBackground(AZURE_BG);
            if (texBg.id != 0) DrawTexturePro(texBg, (Rectangle){0,0,(float)texBg.width,(float)texBg.height}, (Rectangle){0,0,(float)WIN_W,(float)WIN_H}, (Vector2){0,0}, 0.0f, WHITE);
              if (wordCompletePause) {
                if (GetTime() - wordCompletePauseStart >= 1.2) {
                    wordCompletePause = false;
                    if (pendingRoundWin) {
                        roundsWon++;
                        lastRoundWon = true;
                        state = S_ROUND_END;
                    } else {
                        currentWordIndex++;
                        LoadCurrentWordFromRound();
                    }
                }
            }
            // Home / tooltip
            DrawHomeButton(homeBtn, BLACK_BORDER, PANEL_GREY);
            if (mousePressed && homeHover) { state = S_MENU_ROUNDS; continue; }
            if (homeHover) {
                const char *t = "Home (Main Menu)";
                Vector2 tsz = MeasureTextEx(gameFont, t, 18, 1);
                DrawRectangle((int)(mouse.x + 14), (int)(mouse.y + 8), (int)(tsz.x + 12), (int)(tsz.y + 10), PANEL_GREY);
                DrawRectangleLines((int)(mouse.x + 14), (int)(mouse.y + 8), (int)(tsz.x + 12), (int)(tsz.y + 10), BLACK);
                DrawTextEx(gameFont, t, (Vector2){mouse.x + 20, mouse.y + 12}, 18, 1, BLACK);
            }

            DrawRightStats();

            // Word area
            Rectangle wordBox = {80, 130, WIN_W - 360, 140};
            DrawRectangleRec(wordBox, WORD_BG);
            DrawRectangleLinesEx(wordBox, 3, BLACK);

            int len = (int)strlen(displayWord);
            if (len > 0) {
                float tileW = 56; float gap = 14;
                float totalW = len * tileW + (len - 1) * gap;
                float startX = wordBox.x + (wordBox.width - totalW) / 2;
                float y = wordBox.y + 18;
                for (int i = 0; i < len; ++i) {
                    Rectangle tile = { startX + i*(tileW + gap), y, tileW, tileW };
                    Color bg = (displayWord[i] == '_') ? TILE_GREY : (Color){255,245,200,255};
                    DrawRectangleRec(tile, bg);
                    DrawRectangleLinesEx(tile, 2, BLACK_BORDER);
                    char txt[2] = { displayWord[i] == '\0' ? ' ' : displayWord[i], '\0' };

                    Vector2 tsz = MeasureTextEx(gameFont, txt, 28, 1);
                    DrawTextEx(gameFont, txt, (Vector2){ tile.x + (tile.width - tsz.x)/2, tile.y + (tile.height - tsz.y)/2 }, 28.0f, 1.0f, BLACK);
                }
            } else {
                DrawTextEx(gameFont, "(no word)", (Vector2){wordBox.x + 24, wordBox.y + 48}, 28, 1, BLACK);
            }

            // Letters grid (mouse clicks)
            float tileW = 64; float tileH = 64;
            float baseX = 80; float baseY = 320;
            Vector2 mp_local = GetMousePosition();

            for (int i = 0; i < 26; ++i) {
                int r = i / 10;
                int c = i % 10;
                if (i >= 20) { r = 2; c = i - 20; }
                Rectangle t = { baseX + c*(tileW + 14), baseY + r*(tileH + 18), tileW, tileH };
                char letter = 'A' + i;
                char label[2] = { letter, '\0' };

                if (usedLetters[i]) {
                    DrawRectangleRec(t, TILE_DISABLED);
                    DrawRectangleLinesEx(t, 2, BLACK_BORDER);
                    Vector2 s = MeasureTextEx(gameFont, label, 28, 1);
                    DrawTextEx(gameFont, label, (Vector2){ t.x + (t.width - s.x)/2, t.y + (t.height - s.y)/2 }, 28.0f, 1.0f, (Color){90,90,90,255});
                } else {
                    bool hovering = CheckCollisionPointRec(mp_local, t);
                    Color bg = hovering ? (Color){245,245,245,255} : PANEL_GREY;
                    DrawRectangleRec(t, bg);
                    DrawRectangleLinesEx(t, 2, BLACK_BORDER);
                    Vector2 s = MeasureTextEx(gameFont, label, 28, 1);
                    DrawTextEx(gameFont, label, (Vector2){ t.x + (t.width - s.x)/2, t.y + (t.height - s.y)/2 }, 28.0f, 1.0f, BLACK);

                    if (mousePressed && hovering) {             
                        usedLetters[i] = true;
                        char ch = (char)('a' + i);
                        int newly = RevealLetterAndCountNew(ch);
                        if (newly > 0) {
                            // correct
                        } else {
                            wrongAttempts++;
                            totalScore -= 1;
                        }
                        if (wrongAttempts >= maxWrongAllowed) {
                            // reveal full word
                            for (int k = 0; chosenWord[k]; ++k) if (displayWord[k] == '_') displayWord[k] = chosenWord[k];
                             lastRoundWon = false;
                            state = S_ROUND_END;
                        } else if (IsWordComplete()) {
                            totalScore += 5;
                            wordCompletePause = true;
                            wordCompletePauseStart = GetTime();
                            pendingRoundWin = (currentWordIndex + 1 >= wordsThisRound);
                        }
                    }
                }
            }

            // Hint bulb
            float bulbX = WIN_W - 120;
            float bulbY = baseY + 3*(tileH + 18) + 8;
            Rectangle bulbRect = { bulbX, bulbY, 72, 72 };

            if (texHint.id != 0) {
                float scale = fminf(bulbRect.width / (float)texHint.width, bulbRect.height / (float)texHint.height);
                Vector2 pos = { bulbRect.x + (bulbRect.width - texHint.width * scale)/2.0f,
                                bulbRect.y + (bulbRect.height - texHint.height * scale)/2.0f };
                DrawTextureEx(texHint, pos, 0.0f, scale, WHITE);
                DrawRectangleLinesEx(bulbRect, 2, BLACK_BORDER);
            } else {
                DrawCircle(bulbRect.x + bulbRect.width*0.5f, bulbRect.y + bulbRect.height*0.45f, 26, BULB_YELLOW);
                DrawRectangleRec((Rectangle){ bulbRect.x + bulbRect.width*0.38f, bulbRect.y + bulbRect.height*0.65f, bulbRect.width*0.24f, bulbRect.height*0.12f }, (Color){150,150,150,255});
                DrawRectangleLinesEx(bulbRect, 2, BLACK_BORDER);
            }

            bool bulbHover = CheckCollisionPointRec(mouse, bulbRect);
            if (bulbHover) {
                const char *tip = hintUsed ? "Hint used" : "Hint (-1 point)";
                Vector2 tsz = MeasureTextEx(gameFont, tip, 18, 1);
                DrawRectangle((int)(mouse.x + 14), (int)(mouse.y + 8), (int)(tsz.x + 12), (int)(tsz.y + 10), PANEL_GREY);
                DrawRectangleLines((int)(mouse.x + 14), (int)(mouse.y + 8), (int)(tsz.x + 12), (int)(tsz.y + 10), BLACK);
                DrawTextEx(gameFont, tip, (Vector2){mouse.x + 20, mouse.y + 12}, 18, 1, BLACK);
            }

            if (mousePressed && bulbHover && !hintUsed && !wordCompletePause) {
                if (UseHint()) {
                    hintUsed = true;
                    totalScore -= 1; // hint cost = -1
                    if (IsWordComplete()) {
                        totalScore += 5;
                        wordCompletePause = true;
                        wordCompletePauseStart = GetTime();
                        pendingRoundWin = (currentWordIndex + 1 >= wordsThisRound);
                    }
                }
            }

            EndDrawing();
            continue;
        }

        if (state == S_ROUND_END) {
            BeginDrawing();
            ClearBackground((Color){240,255,255,255});
            if (texBg.id != 0) DrawTexturePro(texBg, (Rectangle){0,0,(float)texBg.width,(float)texBg.height}, (Rectangle){0,0,(float)WIN_W,(float)WIN_H}, (Vector2){0,0}, 0.0f, WHITE);

            Rectangle homeBtnLocal = { 18, 12, 56, 44 };
            DrawHomeButton(homeBtnLocal, BLACK, (Color){220,220,220,255});
            if (mousePressed && CheckCollisionPointRec(mouse, homeBtnLocal)) {
                totalScore = 0; roundsWon = 0; currentRound = 1; state = S_MENU_ROUNDS; memset(globalUsedIndices,0,sizeof(globalUsedIndices)); EndDrawing(); continue;
            }

            // If last action completed word(s), then round cleared; else lost
            bool roundCleared = IsWordComplete();
            // But a safer indicator: if we reached end of round (currentWordIndex == wordsThisRound-1 && IsWordComplete)
            // For display we'll use whether at least one word was completed this round (roundsWon incremented earlier).
            if (lastRoundWon) {
                DrawBoldText(gameFont, "Round Cleared!", (Vector2){ (WIN_W-260)/2, 80 }, 36.0f, 1.0f, BLACK);
                DrawTextEx(gameFont, TextFormat("Words cleared this round: %d", wordsThisRound), (Vector2){ (WIN_W-300)/2, 140 }, 26.0f, 1.0f, BLACK);
                DrawTextEx(gameFont, TextFormat("Score: %d", totalScore), (Vector2){ (WIN_W-240)/2, 200 }, 22.0f, 1.0f, BLACK);
            } else {
                DrawBoldText(gameFont, "Better luck next time", (Vector2){ (WIN_W-420)/2, 80 }, 36.0f, 1.0f, BLACK);
                DrawTextEx(gameFont, TextFormat("Word was: %s", chosenWord), (Vector2){ (WIN_W-300)/2, 160 }, 26.0f, 1.0f, BLACK);
                DrawTextEx(gameFont, TextFormat("Score: %d", totalScore), (Vector2){ (WIN_W-240)/2, 220 }, 22.0f, 1.0f, BLACK);
            }

            Rectangle nextR = { (WIN_W/2) - 190, 320, 160, 50 };
            Rectangle menuR = { (WIN_W/2) + 30, 320, 160, 50 };
            DrawBoxedText(gameFont, "Next Round", nextR, 22.0f, BLACK, (Color){220,220,220,255}, BLACK);
            DrawBoxedText(gameFont, "Main Menu", menuR, 22.0f, BLACK, (Color){220,220,220,255}, BLACK);

            if (mousePressed) {
                if (CheckCollisionPointRec(mouse, nextR)) {
                    // advance
                    currentRound++;
                    if (currentRound > chosenRounds) {
                        // finished all rounds => evaluate final
                        if (totalScore >= 15) {
                            StartConfetti(); state = S_CONFETTI;
                        } else {
                            state = S_GAME_END;
                        }
                    } else {
                        // prepare next round
                        PrepareRound();
                        state = S_PLAYING;
                    }
                }
                if (CheckCollisionPointRec(mouse, menuR)) {
                    totalScore = 0; roundsWon = 0; currentRound = 1; state = S_MENU_ROUNDS; memset(globalUsedIndices,0,sizeof(globalUsedIndices));
                }
            }

            DrawRightStats();
            EndDrawing();
            continue;
        }

        if (state == S_CONFETTI) {
            BeginDrawing();
            ClearBackground((Color){240,255,255,255});
            bool alive = UpdateConfetti(dt);
            for (int i = 0; i < MAX_CONFETTI; ++i) {
                if (confetti[i].life > 0) DrawRectangleV(confetti[i].pos, (Vector2){ confetti[i].size, confetti[i].size }, confetti[i].col);
            }

            const char *winTxt = "YOU WON!";
            Vector2 wSz = MeasureTextEx(gameFont, winTxt, 48, 1);
            DrawBoldText(gameFont, winTxt, (Vector2){ (WIN_W - wSz.x) / 2.0f, (WIN_H - wSz.y) / 2.0f - 40 }, 48.0f, 1.0f, BLACK);
            DrawTextEx(gameFont, TextFormat("Final Score: %d", totalScore), (Vector2){ (WIN_W-260)/2, (WIN_H/2) + 40 }, 28.0f, 1.0f, BLACK);

            Rectangle menuR = { (WIN_W-160)/2, WIN_H - 100, 160, 50 };
            DrawBoxedText(gameFont, "Main Menu", menuR, 20.0f, BLACK, (Color){220,220,220,255}, BLACK);

            if (!alive) { confettiRunning = false; state = S_GAME_END; }

            if (mousePressed && CheckCollisionPointRec(mouse, menuR)) {
                totalScore = 0; roundsWon = 0; currentRound = 1; state = S_MENU_ROUNDS; memset(globalUsedIndices,0,sizeof(globalUsedIndices));
            }

            DrawRightStats();
            EndDrawing();
            continue;
        }
            

        if (state == S_CONFETTI) {
            BeginDrawing();
            ClearBackground(AZURE_BG);
            if (texBg.id != 0) DrawTexturePro(texBg, (Rectangle){0,0,(float)texBg.width,(float)texBg.height},
                                              (Rectangle){0,0,(float)WIN_W,(float)WIN_H}, (Vector2){0,0}, 0.0f, WHITE);

            // Update and draw confetti
            float dt = GetFrameTime();
            bool running = UpdateConfetti(dt);
            for (int i = 0; i < MAX_CONFETTI; ++i) {
                if (confetti[i].life > 0) {
                    DrawRectangleV(confetti[i].pos, (Vector2){confetti[i].size, confetti[i].size}, confetti[i].col);
                }
            }

            DrawBoldText(gameFont, "Congratulations!", (Vector2){ (WIN_W-400)/2, 200 }, 48.0f, 1.0f, BLACK);
            DrawTextEx(gameFont, TextFormat("Final Score: %d", totalScore), (Vector2){ (WIN_W-300)/2, 280 }, 28.0f, 1.0f, BLACK);

            Rectangle menuR = { (WIN_W-200)/2, 400, 200, 60 };
            DrawBoxedText(gameFont, "Main Menu", menuR, 28.0f, BLACK, (Color){220,220,220,255}, BLACK_BORDER);

            if (mousePressed && CheckCollisionPointRec(mouse, menuR)) {
                totalScore = 0; roundsWon = 0; currentRound = 1; state = S_MENU_ROUNDS;
                memset(globalUsedIndices,0,sizeof(globalUsedIndices));
            }

            // Stop confetti if done
            if (!running) confettiRunning = false;

            EndDrawing();
            continue;
        }
        if (state == S_GAME_END) {
            BeginDrawing();
            ClearBackground(AZURE_BG);
            DrawBoldText(gameFont, "Game Over", (Vector2){ (WIN_W-240)/2, 200 }, 48.0f, 1.0f, BLACK);
            DrawTextEx(gameFont, TextFormat("Final Score: %d", totalScore), (Vector2){ (WIN_W-220)/2, 280 }, 28.0f, 1.0f, BLACK);

            Rectangle menuR = { (WIN_W-200)/2, 380, 200, 60 };
            DrawBoxedText(gameFont, "Main Menu", menuR, 28.0f, BLACK, (Color){220,220,220,255}, BLACK_BORDER);

            if (mousePressed && CheckCollisionPointRec(mouse, menuR)) {
                totalScore = 0; roundsWon = 0; currentRound = 1; state = S_MENU_ROUNDS;
                memset(globalUsedIndices,0,sizeof(globalUsedIndices));
            }

            // --- CORRECTION: Temporarily fix the display value ---
            currentRound--; 
            DrawRightStats();
            currentRound++; // Restore the value before resetting the game/returning to menu
            // --- END CORRECTION ---
            
            EndDrawing();
            continue;
        }
    

    
    if (texHint.id != 0) UnloadTexture(texHint);
    if (texBg.id != 0) UnloadTexture(texBg);
    if (texStart.id != 0) UnloadTexture(texStart);
    if (gameFont.texture.id != 0 && gameFont.texture.id != GetFontDefault().texture.id) UnloadFont(gameFont);

    CloseWindow();
    return 0;
}
}


