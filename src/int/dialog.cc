#include "int/dialog.h"

#include <string.h>

#include "int/memdbg.h"
#include "int/movie.h"
#include "int/window.h"
#include "platform_compat.h"
#include "plib/gnw/gnw.h"
#include "plib/gnw/input.h"
#include "plib/gnw/text.h"

namespace fallout {

struct DialogOption {
    char* text;
    union {
        int proc;
        char* string;
    };
    int kind;
    int field_C;
    int field_10;
    int flags;
    short font;
    short drawFlags;
};

struct DialogReply {
    void* text;
    char* label;
    void* audio;
    DialogOption* options;
    int optionsCount;
    int field_14;
    int field_18; // probably font number
};

struct Dialog {
    Program* program;
    DialogReply* replies;
    int repliesCount;
    int currentReply;
    int currentReplyIndex;
    int field_14;
    int field_18;
};

typedef struct DialogWindowData {
    short flags;
    int width;
    int height;
    int x;
    int y;
    char* backgroundFileName;
} DialogWindowData;

// NOTE: There are |upButton| and |downButton| variables which are
// definitely instances of some struct. The values are set only via
// scripting functions, however they are never read back. It's
// impossible to understand the meaning of the fields and give
// them names. I've commented my guesses based on intuition.
typedef struct DialogScrollButtonData {
    int field_0; // x
    int field_4; // y
    int field_8; // flags
    char* field_C; // normal image file name
    char* field_10; // pressed image file name
    char* field_14; // hover image file name
    char* field_18; // mask or disabled image file name
} DialogScrollButtonData;

static DialogReply* getReply();
static void replyAddOption(const char* optionText, const char* proc, int flags);
static void replyAddOptionProc(const char* optionText, int proc, int flags);
static void optionFree(DialogOption* option);
static void replyFree();
static int endDialog();
static void printLine(int win, char** strings, int strings_num, int width, int height, int left, int top, int a8, int a9);
static void printStr(int win, char* str, int width, int height, int left, int top, int a7, int a8, int tabWidth);
static int abortReply(int checkMouse);
static void endReply();
static void drawStr(int win, char* str, int font, int width, int height, int left, int top, int a8, int a9, int a10);

// 0x5184B4
static int tods = -1;

// 0x5184B8
static int topDialogLine = 0;

// 0x5184BC
static int topDialogReply = 0;

// 0x5184E4
DialogWinDrawCallback* replyWinDrawCallback = NULL;

// 0x5184E8
DialogWinDrawCallback* optionsWinDrawCallback = NULL;

// 0x5184EC
static int defaultBorderX = 7;

// 0x5184F0
static int defaultBorderY = 7;

// 0x5184F4
static int defaultSpacing = 5;

// 0x5184F8
static int replyRGBset = 0;

// 0x5184FC
static int optionRGBset = 0;

// 0x518500
static int exitDialog = 0;

// 0x518504
static int inDialog = 0;

// 0x518508
static int mediaFlag = 2;

// 0x56DAE0
static Dialog dialog[4];

// 0x56DB60
static DialogWindowData defaultOption;

// 0x56DB78
static DialogWindowData defaultReply;

// 0x56DB90
static int replyPlaying;

// 0x56DB94
static int replyWin = -1;

// 0x56DB98
static int replyG;

// 0x56DB9C
static int replyB;

// 0x56DBA4
static int optionG;

// 0x56DBA8
static int replyR;

// 0x56DBAC
static int optionB;

// 0x56DBB0
static int optionR;

// 0x56DBB4
static DialogScrollButtonData downButton;

// 0x56DBD0
static char* replyTitleDefault;

// 0x56DBD4
static DialogScrollButtonData upButton;

// 0x42F434
DialogReply* getReply()
{
    DialogReply* reply = &(dialog[tods].replies[dialog[tods].currentReply]);
    DialogOption* options;
    if (reply->options == NULL) {
        reply->field_14 = 1;
        options = (DialogOption*)mymalloc(sizeof(DialogOption), __FILE__, __LINE__); // "..\\int\\DIALOG.C", 789
    } else {
        reply->field_14++;
        options = (DialogOption*)myrealloc(reply->options, sizeof(DialogOption) * reply->field_14, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 793
    }
    reply->options = options;

    return reply;
}

// 0x42F4C0
static void replyAddOption(const char* optionText, const char* proc, int flags)
{
    DialogReply* reply = getReply();
    int index = reply->field_14 - 1;
    reply->options[index].kind = 2;

    if (optionText != NULL) {
        char* optionTextCopy = (char*)mymalloc(strlen(optionText) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 805
        strcpy(optionTextCopy, optionText);
        reply->options[index].text = optionTextCopy;
    } else {
        reply->options[index].text = NULL;
    }

    if (proc != NULL) {
        char* replyTextCopy = (char*)mymalloc(strlen(proc) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 810
        strcpy(replyTextCopy, proc);
        reply->options[index].string = replyTextCopy;
    } else {
        reply->options[index].string = NULL;
    }

    reply->options[index].font = windowGetFont();
    reply->options[index].drawFlags = defaultOption.flags;
    reply->options[index].flags = flags;
}

// 0x42F624
static void replyAddOptionProc(const char* optionText, int proc, int flags)
{
    DialogReply* reply = getReply();
    int index = reply->field_14 - 1;

    reply->options[index].kind = 1;

    if (optionText != NULL) {
        char* optionTextCopy = (char*)mymalloc(strlen(optionText) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 830
        strcpy(optionTextCopy, optionText);
        reply->options[index].text = optionTextCopy;
    } else {
        reply->options[index].text = NULL;
    }

    reply->options[index].proc = proc;

    reply->options[index].font = windowGetFont();
    reply->options[index].drawFlags = defaultOption.flags;
    reply->options[index].flags = flags;
}

// 0x42F714
static void optionFree(DialogOption* option)
{
    if (option->text != NULL) {
        myfree(option->text, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 844
    }

    if (option->kind == 2) {
        if (option->string != NULL) {
            myfree(option->string, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 846
        }
    }
}

// 0x42F754
static void replyFree()
{
    Dialog* dialog = &(dialog[tods]);
    for (int i = 0; i < dialog->repliesCount; i++) {
        DialogReply* reply = &(dialog[tods].replies[i]);

        if (reply->options != NULL) {
            for (int j = 0; j < reply->field_14; j++) {
                optionFree(&(reply->options[j]));
            }

            myfree(reply->options, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 857
        }

        if (reply->audio != NULL) {
            myfree(reply->audio, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 860
        }

        if (reply->label != NULL) {
            myfree(reply->label, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 862
        }

        if (reply->text != NULL) {
            myfree(reply->text, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 864
        }
    }

    if (dialog->replies != NULL) {
        myfree(dialog->replies, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 867
    }
}

// 0x42FB94
static int endDialog()
{
    if (tods == -1) {
        return -1;
    }

    topDialogReply = dialog[tods].currentReplyIndex;
    replyFree();

    if (replyTitleDefault != NULL) {
        myfree(replyTitleDefault, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 986
        replyTitleDefault = NULL;
    }

    --tods;

    return 0;
}

// 0x42FC70
static void printLine(int win, char** strings, int strings_num, int width, int height, int left, int top, int a8, int a9)
{
    for (int i = 0; i < strings_num; i++) {
        int lineY = a7 + i * text_height();
        windowPrintBuf(win, strings[i], strlen(strings[i]), width, height + top, left, lineY, a8, a9);
    }
}

// 0x42FCF0
static void printStr(int win, char* str, int width, int height, int left, int top, int a7, int a8, int tabWidth)
{
    int strings_num;
    char** strings = windowWordWrap(str, width, 0, &strings_num);
    printLine(win, strings, strings_num, width, height, left, top, a7, a8);
    windowFreeWordList(strings, strings_num);
}

// 0x430104
static int abortReply(int checkMouse)
{
    switch (replyPlaying) {
    case 2:
        return moviePlaying() == 0;
    case 3:
        return 1;
    }

    int result = 1;
    if (checkMouse) {
        if (replyWin != -1) {
            if (!(mouse_get_buttons() & 0x10)) {
                result = 0;
            } else {
                int x, y;
                mouse_get_position(&x, &y);

                if (win_get_top_win(x, y) != replyWin) {
                    result = 0;
                }
            }
        }
    }
    return result;
}

// 0x430180
static void endReply()
{
    if (replyPlaying != 2) {
        if (replyPlaying == 1) {
            if (!(mediaFlag & 2) && replyWin != -1) {
                win_delete(replyWin);
                replyWin = -1;
            }
        } else if (replyPlaying != 3 && replyWin != -1) {
            win_delete(replyWin);
            replyWin = -1;
        }
    }
}

// 0x4301E8
static void drawStr(int win, char* str, int font, int width, int height, int left, int top, int a8, int a9, int a10)
{
    int old_font = windowGetFont();
    windowSetFont(font);

    printStr(win, str, width, height, left, top, a8, a9, a10);

    Rect rect;
    rect.ulx = left;
    rect.uly = top;
    rect.lrx = width + left;
    rect.lry = height + top;
    win_draw_rect(win, &rect);
    windowSetFont(old_font);
}

// 0x430D40
int dialogStart(Program* program)
{
    if (tods == 3) {
        return 1;
    }

    tods++;

    Dialog* ptr = &(dialog[tods]);
    ptr->program = program;
    ptr->replies = NULL;
    ptr->repliesCount = 0;
    ptr->currentReply = -1;
    ptr->currentReplyIndex = -1;
    ptr->field_14 = 1;
    ptr->field_18 = 1;

    return 0;
}

// 0x430DB8
int dialogRestart()
{
    if (tods == -1) {
        return 1;
    }

    dialog[tods].currentReplyIndex = 0;

    return 0;
}

// 0x430DE4
int dialogGotoReply(const char* label)
{
    if (tods == -1) {
        return 1;
    }

    if (label != NULL) {
        Dialog* dialog = &(dialog[tods]);
        for (int i = 0; i < dialog->repliesCount; i++) {
            DialogReply* reply = &(dialog->replies[i]);
            if (reply->label != NULL && compat_stricmp(reply->label, label) == 0) {
                dialog->currentReplyIndex = i;
                return 0;
            }
        }

        return 1;
    }

    dialog[tods].currentReplyIndex = 0;

    return 0;
}

// 0x430E84
int dialogTitle(const char* title)
{
    if (replyTitleDefault != NULL) {
        myfree(replyTitleDefault, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2561
    }

    if (title != NULL) {
        replyTitleDefault = (char*)mymalloc(strlen(title) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2564
        strcpy(replyTitleDefault, title);
    } else {
        replyTitleDefault = NULL;
    }

    return 0;
}

// 0x430EFC
int dialogReply(const char* a1, const char* a2)
{
    // TODO: Incomplete.
    // _replyAddNew(a1, a2);
    return 0;
}

// 0x430F04
int dialogOption(const char* optionText, const char* replyText)
{
    if (dialog[tods].currentReply == -1) {
        return 0;
    }

    replyAddOption(optionText, replyText, 0);

    return 0;
}

// 0x430F38
int dialogOptionProc(const char* optionText, int proc)
{
    if (dialog[tods].currentReply == -1) {
        return 1;
    }

    replyAddOptionProc(optionText, proc, 0);

    return 0;
}

// 0x430FD4
int dialogMessage(const char* a1, const char* a2, int timeout)
{
    // TODO: Incomplete.
    return -1;
}

// 0x431088
int dialogGo(int a1)
{
    // TODO: Incomplete.
    return -1;
}

// 0x431184
int dialogGetExitPoint()
{
    return topDialogLine + (topDialogReply << 16);
}

// 0x431198
int dialogQuit()
{
    if (inDialog) {
        exitDialog = 1;
    } else {
        endDialog();
    }

    return 0;
}

// 0x4311B8
int dialogSetOptionWindow(int x, int y, int width, int height, char* backgroundFileName)
{
    defaultOption.x = x;
    defaultOption.y = y;
    defaultOption.width = width;
    defaultOption.height = height;
    defaultOption.backgroundFileName = backgroundFileName;

    return 0;
}

// 0x4311E0
int dialogSetReplyWindow(int x, int y, int width, int height, char* backgroundFileName)
{
    defaultReply.x = x;
    defaultReply.y = y;
    defaultReply.width = width;
    defaultReply.height = height;
    defaultReply.backgroundFileName = backgroundFileName;

    return 0;
}

// 0x431208
int dialogSetBorder(int x, int y)
{
    defaultBorderX = x;
    defaultBorderY = y;

    return 0;
}

// 0x431218
int dialogSetScrollUp(int button, int x, char* normalImage, char* pressedImage, char* hoverImage, char* disabledImage, int y)
{
    upButton.field_0 = button;
    upButton.field_4 = x;

    if (upButton.field_C != NULL) {
        myfree(upButton.field_C, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2750
    }
    upButton.field_C = normalImage;

    if (upButton.field_10 != NULL) {
        myfree(upButton.field_10, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2752
    }
    upButton.field_10 = pressedImage;

    if (upButton.field_14 != NULL) {
        myfree(upButton.field_14, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2754
    }
    upButton.field_14 = hoverImage;

    if (upButton.field_18 != NULL) {
        myfree(upButton.field_18, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2756
    }
    upButton.field_18 = disabledImage;

    upButton.field_8 = y;

    return 0;
}

// 0x4312C0
int dialogSetScrollDown(int button, int x, char* normalImage, char* pressedImage, char* hoverImage, char* disabledImage, int y)
{
    downButton.field_0 = button;
    downButton.field_4 = x;

    if (downButton.field_C != NULL) {
        myfree(downButton.field_C, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2765
    }
    downButton.field_C = normalImage;

    if (downButton.field_10 != NULL) {
        myfree(downButton.field_10, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2767
    }
    downButton.field_10 = pressedImage;

    if (downButton.field_14 != NULL) {
        myfree(downButton.field_14, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2769
    }
    downButton.field_14 = hoverImage;

    if (downButton.field_18 != NULL) {
        myfree(downButton.field_18, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2771
    }
    downButton.field_18 = disabledImage;

    downButton.field_8 = y;

    return 0;
}

// 0x431368
int dialogSetSpacing(int value)
{
    defaultSpacing = value;

    return 0;
}

// 0x431370
int dialogSetOptionColor(float r, float g, float b)
{
    optionR = (int)(r * 31.0);
    optionG = (int)(g * 31.0);
    optionB = (int)(b * 31.0);

    optionRGBset = 1;

    return 0;
}

// 0x4313C8
int dialogSetReplyColor(float r, float g, float b)
{
    replyR = (int)(r * 31.0);
    replyG = (int)(g * 31.0);
    replyB = (int)(b * 31.0);

    replyRGBset = 1;

    return 0;
}

// 0x431420
int dialogSetOptionFlags(short flags)
{
    defaultOption.flags = flags;

    return 1;
}

// 0x431420
int dialogSetReplyFlags(short flags)
{
    defaultReply.flags = flags;

    return 1;
}

// 0x431430
void initDialog()
{
}

// 0x431434
void dialogClose()
{
    if (upButton.field_C) {
        myfree(upButton.field_C, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2818
    }

    if (upButton.field_10) {
        myfree(upButton.field_10, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2819
    }

    if (upButton.field_14) {
        myfree(upButton.field_14, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2820
    }

    if (upButton.field_18) {
        myfree(upButton.field_18, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2821
    }

    if (downButton.field_C) {
        myfree(downButton.field_C, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2823
    }

    if (downButton.field_10) {
        myfree(downButton.field_10, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2824
    }

    if (downButton.field_14) {
        myfree(downButton.field_14, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2825
    }

    if (downButton.field_18) {
        myfree(downButton.field_18, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2826
    }
}

// 0x431518
int dialogGetDialogDepth()
{
    return tods;
}

// 0x431520
void dialogRegisterWinDrawCallbacks(DialogWinDrawCallback* reply, DialogWinDrawCallback* options)
{
    replyWinDrawCallback = reply;
    optionsWinDrawCallback = options;
}

// 0x431530
int dialogToggleMediaFlag(int flag)
{
    if ((flag & mediaFlag) == flag) {
        mediaFlag &= ~flag;
    } else {
        mediaFlag |= flag;
    }

    return mediaFlag;
}

// 0x431554
int dialogGetMediaFlag()
{
    return mediaFlag;
}

} // namespace fallout
