#include "console.h"

#include <windows.h>

#include <stdio.h>
#include <string.h>

#define ANSWER_SIZE 64

static void skip_rest_of_line(void)
{
    int character;

    do {
        character = getchar();
    } while (character != '\n' && character != EOF);
}

/* Keys that were pressed while the program was busy do not count as an answer. */
char console_ask(const char *prompt)
{
    char answer[ANSWER_SIZE];

    FlushConsoleInputBuffer(GetStdHandle(STD_INPUT_HANDLE));
    printf("%s ", prompt);
    fflush(stdout);

    if (!fgets(answer, sizeof(answer), stdin)) {
        return END_OF_INPUT;
    }

    if (!strchr(answer, '\n')) {
        skip_rest_of_line();
    }

    return answer[0];
}

bool console_confirm(const char *question)
{
    puts(question);

    for (;;) {
        switch (console_ask("(i/n):")) {
        case 'i':
        case 'I':
            return true;
        case 'n':
        case 'N':
        case END_OF_INPUT:
            return false;
        }
    }
}
