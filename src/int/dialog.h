#ifndef FALLOUT_INT_DIALOG_H_
#define FALLOUT_INT_DIALOG_H_

#include "int/intrpret.h"

namespace fallout {

typedef void DialogWinDrawCallback(int win);

extern DialogWinDrawCallback* replyWinDrawCallback;
extern DialogWinDrawCallback* optionsWinDrawCallback;

int dialogStart(Program* program);
int dialogRestart();
int dialogGotoReply(const char* label);
int dialogTitle(const char* title);
int dialogReply(const char* a1, const char* a2);
int dialogOption(const char* optionText, const char* replyText);
int dialogOptionProc(const char* optionText, int proc);
int dialogMessage(const char* a1, const char* a2, int timeout);
int dialogGo(int a1);
int dialogGetExitPoint();
int dialogQuit();
int dialogSetOptionWindow(int x, int y, int width, int height, char* backgroundFileName);
int dialogSetReplyWindow(int x, int y, int width, int height, char* backgroundFileName);
int dialogSetBorder(int x, int y);
int dialogSetScrollUp(int button, int x, char* normalImage, char* pressedImage, char* hoverImage, char* disabledImage, int y);
int dialogSetScrollDown(int button, int x, char* normalImage, char* pressedImage, char* hoverImage, char* disabledImage, int y);
int dialogSetSpacing(int value);
int dialogSetOptionColor(float r, float g, float b);
int dialogSetReplyColor(float r, float g, float b);
int dialogSetOptionFlags(short flags);
int dialogSetReplyFlags(short flags);
void initDialog();
void dialogClose();
int dialogGetDialogDepth();
void dialogRegisterWinDrawCallbacks(DialogWinDrawCallback* reply, DialogWinDrawCallback* options);
int dialogToggleMediaFlag(int flag);
int dialogGetMediaFlag();

} // namespace fallout

#endif /* FALLOUT_INT_DIALOG_H_ */
