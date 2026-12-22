#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "../include/client-messages.h"

// alloca le stringhe per contenere il nome dei temi che il server manda al client
void createThemeNames() {
    for(int i = 0; i < NUMBER_THEMES; i++){
        theme_names[i] = malloc(BUF_LEN);
        if (theme_names[i] == NULL) {
            perror("malloc");
            exit(EXIT_FAILURE);
        }
        theme_names[i][0] = '\0';
    }
}

// dealloca le stringhe 
void freeThemeNames() {
    for(int i = 0; i < NUMBER_THEMES; i++){
        free(theme_names[i]);
        theme_names[i] = NULL;
    }
}

void loadCmessGreeting(Cmess* cmess){
    snprintf(cmess->message, sizeof(cmess->message),
             "\nTrivia Quiz\n"
             "++++++++++++++++++++++++++++++++++++++++++++\n"
             "Menù:\n"
             "1 - Comincia una sessione di Trivia\n"
             "2 - Esci\n"
             "++++++++++++++++++++++++++++++++++++++++++++\n"
             "La tua scelta:\n");
}

void loadCmessThemes(Cmess* cmess){
    size_t offset = 0;
    size_t cap = sizeof(cmess->message);
    int n = snprintf(cmess->message + offset, cap - offset,
                     "\nQuiz disponibili:\n"
                     "++++++++++++++++++++++++++++++++++++++++++++\n");
    if (n > 0 && (size_t)n < cap - offset) offset += (size_t)n;

    if(number_themes == 0) {
        n = snprintf(cmess->message + offset, cap - offset,
                     "Hai completato tutti i temi disponibili!\n");
        if (n > 0 && (size_t)n < cap - offset) offset += (size_t)n;
    }
    for(int i = 0; i < number_themes && i < NUMBER_THEMES; i++){
        n = snprintf(cmess->message + offset, cap - offset, "%d - %s\n", (i+1), theme_names[i]);
        if (n > 0 && (size_t)n < cap - offset) offset += (size_t)n;
    }
    snprintf(cmess->message + offset, cap - offset,
             "++++++++++++++++++++++++++++++++++++++++++++\n"
             "La tua scelta:\n");
}

void loadCmessUsername(Cmess* cmess) {
    snprintf(cmess->message, sizeof(cmess->message),
             "\nTrivia Quiz\n"
             "++++++++++++++++++++++++++++++++++++++++++++\n"
             "Scegli un nickname (deve essere univoco):\n");
}

void loadCmessQuestion(Cmess* cmess, int theme_index) {
    const char *theme_name = (theme_index >= 0 && theme_index < number_themes)
                             ? theme_names[theme_index]
                             : "";
    snprintf(cmess->message, sizeof(cmess->message),
             "\nQuiz - %s\n"
             "++++++++++++++++++++++++++++++++++++++++++++\n",
             theme_name);
}

void showCmess(Cmess* cmess){
    printf("%s", cmess->message);
}

// resetta tutti i nomi dei temi e il contatore dei temi che il server manda al client
void resetThemeNames(){
    for(int i = 0; i < number_themes; i++){
        strcpy(theme_names[i], "");
    }
    number_themes = 0;
}
