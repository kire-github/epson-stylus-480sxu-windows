/* A small window with one question and two or three answers. */
#ifndef QUESTION_H
#define QUESTION_H

#include <windows.h>

#include <stdbool.h>

typedef enum { ANSWER_CANCEL, ANSWER_FIRST, ANSWER_SECOND } answer_t;

/* Without a text for "cancel" there are only two buttons. */
typedef struct {
    const wchar_t *heading;
    const wchar_t *text;
    const wchar_t *first;
    const wchar_t *second;
    const wchar_t *cancel;
    bool shows_pattern;
} question_t;

/* Waits for the answer. Closing the window counts as cancelling. */
answer_t question_ask(HWND owner, const question_t *question);

#endif
