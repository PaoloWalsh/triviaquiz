#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include "../include/theme.h"
#include "../include/constants.h"


// funzione di utilità per eliminare eventuali '\r' o '\n' in fondo alla stringa
static void removeNewLineChar(char *string) {
    size_t len = strlen(string);
    while (len > 0 && (string[len - 1] == '\n' || string[len - 1] == '\r')) {
        string[--len] = '\0';
    }
}

static int equalsIgnoreCase(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

// crea un tema caricando le domande e risposte in vettori e aggiunge il tema al vettore mantenuto dal server
void createTheme(const char* name) {
    if(themes_created >= NUMBER_THEMES)
        return;
    Theme* theme = malloc(sizeof(Theme));
    if (theme == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    theme->name = malloc(BUF_LEN);
    theme->file_path = malloc(BUF_LEN);
    if (theme->name == NULL || theme->file_path == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    snprintf(theme->name, BUF_LEN, "%s", name);
    snprintf(theme->file_path, BUF_LEN, "txt/%s.txt", theme->name);
    initArray(&theme->ranking);

    FILE* file = fopen(theme->file_path, "r");
    if (file == NULL){
        fprintf(stderr, "Error opening file: %s\n", theme->file_path);
        exit(EXIT_FAILURE);
    }
    for(int i = 0; i < NUMBER_QUESTIONS; i++){
        theme->questions[i] = malloc(BUF_LEN);
        if (theme->questions[i] == NULL) {
            perror("malloc");
            fclose(file);
            exit(EXIT_FAILURE);
        }
        // creo un vector di risposte corrette per ogni domanda
        initArray(&theme->answers[i]);
        char string[BUF_LEN];
        if (fgets(string, sizeof(string), file) == NULL) {
            fprintf(stderr, "Error reading question %d from %s\n", i + 1, theme->file_path);
            fclose(file);
            exit(EXIT_FAILURE);
        }
        snprintf(theme->questions[i], BUF_LEN, "%s", string);
        if (fgets(string, sizeof(string), file) == NULL) {
            fprintf(stderr, "Error reading answer count for question %d from %s\n", i + 1, theme->file_path);
            fclose(file);
            exit(EXIT_FAILURE);
        }
        int number_answers = atoi(string);
        if (number_answers <= 0) {
            fprintf(stderr, "Invalid answer count (%d) in %s\n", number_answers, theme->file_path);
            fclose(file);
            exit(EXIT_FAILURE);
        }
        for(int j = 0; j < number_answers; j++) {
            if (fgets(string, sizeof(string), file) == NULL) {
                fprintf(stderr, "Error reading answer %d for question %d from %s\n", j + 1, i + 1, theme->file_path);
                fclose(file);
                exit(EXIT_FAILURE);
            }
            removeNewLineChar(string);
            char* answer = malloc(BUF_LEN);
            if (answer == NULL) {
                perror("malloc");
                fclose(file);
                exit(EXIT_FAILURE);
            }
            snprintf(answer, BUF_LEN, "%s", string);
            insertArray(&theme->answers[i], answer);
        }
    }
    fclose(file);

    // aggiungo il tema al vettore che contiene i temi
    themes[themes_created] = theme;
    themes_created++;
}

// dato il nome di un tema restituisce l'indice del tema all'interno del vettore mantenuto dal server
int getThemeIndex(const char* theme_name) {
    for(int i = 0; i < themes_created; i++){
        if(strcmp(themes[i]->name, theme_name) == 0)
            return i;
    }
    return -1;
}

// dealloca memoria usata dal tema
void freeTheme(Theme* theme) {
    free(theme->name);
    free(theme->file_path);
    for(int i = 0; i < NUMBER_QUESTIONS; i++){
        for(int j = 0; j < theme->answers[i].used; j++)
            free(theme->answers[i].array[j]);
        freeArray(&theme->answers[i]);
        free(theme->questions[i]);
    }
    freeArray(&theme->ranking);
    free(theme);
}

// verifica che la risposta dell'utente sia uguale a una delle risposte possibili per la domanda in esame
int isCorrectAnswer(int theme_index, int question_index, const char *user_answer){
    if (theme_index < 0 || theme_index >= themes_created ||
        question_index < 0 || question_index >= NUMBER_QUESTIONS ||
        user_answer == NULL) {
        return -1;
    }
    char trimmed_answer[BUF_LEN];
    snprintf(trimmed_answer, sizeof(trimmed_answer), "%s", user_answer);
    removeNewLineChar(trimmed_answer);

    Theme *current_theme = themes[theme_index];
    for(int i = 0; i < current_theme->answers[question_index].used; i++){
        const char* answer = (const char*)current_theme->answers[question_index].array[i];
        if (equalsIgnoreCase(answer, trimmed_answer)) {
            return 1;
        }
    }
    return -1;
}

/* Funzioni per la manipolazioni delle classifiche */

void addClientThemeRanking(Theme *t, ClientInfo* client){
    insertArray(&t->ranking, (void*)client);
}

void removeClientThemeRanking(Theme *t, ClientInfo* client){
    removeArray(&t->ranking, (void*)client);
}

// rimuove i client dalle classifiche, chiamata quando un client si disconnette
void removeClientRankings(ClientInfo* client){
    for(int i = 0; i < NUMBER_THEMES; i++){
        Theme* current_theme = themes[i];
        if(client->themes[i] != 0)  // rimuovo se il tema è completato o iniziato
            removeClientThemeRanking(current_theme, client);
    }
}

// ordina la classifica di un tema in base al punteggio dei client in quel tema
void sortRanking(Theme *t){
    int length = getArrayLength(&t->ranking);
    int theme_index = getThemeIndex(t->name);
    for(int i = 0; i < length; i++){
        ClientInfo *max_client = (ClientInfo*)t->ranking.array[i];
        int max_client_index = i;
        for(int j = i+1; j < length; j++) {
            ClientInfo *current_client = (ClientInfo*)t->ranking.array[j];
            if(max_client->score[theme_index] < current_client->score[theme_index]){
                max_client = current_client;
                max_client_index = j;
            }
        }
        ClientInfo *temp_client = t->ranking.array[i];
        t->ranking.array[i] = (void*)max_client;
        t->ranking.array[max_client_index] = temp_client;

    }
}

// ordina tutte le classifiche
void sortRankings() {
    for(int i = 0; i < NUMBER_THEMES; i++){
        Theme* current_theme = themes[i];
        sortRanking(current_theme);
    }
}

// stampa la classifica
void printRanking(Theme *t){
    printf("\n");
    printf("Tema - ");
    printf("%s", t->name);
    printf(" - Classifica:\n");
    int theme_index = getThemeIndex(t->name);
    int length = getArrayLength(&t->ranking);
    if(length == 0){
        printf("\tClassifica vuota\n");
    }
    for(int i = 0; i < length; i++) {
        ClientInfo* current_client = t->ranking.array[i];
        printf("\t%d. %s, punteggio: %d\n", i+1, current_client->username, current_client->score[theme_index]);
    }
    printf("\n");
}

// stampa tutte le classifiche
void printRankings() {
    for(int i = 0; i < NUMBER_THEMES; i++){
        Theme* current_theme = themes[i];
        printRanking(current_theme);
    }
}

// restituisce in una stringa una classifica
// la dimensione del buffer viene calcolata esattamente
char* getRanking(Theme *t){
    int theme_index = getThemeIndex(t->name);
    int length = getArrayLength(&t->ranking);

    size_t total_len = (size_t)snprintf(NULL, 0, "\nTema - %s - Classifica:\n", t->name);
    if (length == 0) {
        total_len += strlen("\tClassifica vuota\n");
    } else {
        for (int i = 0; i < length; i++) {
            ClientInfo* current_client = t->ranking.array[i];
            total_len += (size_t)snprintf(NULL, 0, "\t%d. %s, punteggio: %d\n",
                                          i + 1, current_client->username,
                                          current_client->score[theme_index]);
        }
    }
    total_len += strlen("\n");

    char *buffer = malloc(total_len + 1);
    if (buffer == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    size_t offset = 0;
    offset += (size_t)snprintf(buffer + offset, total_len + 1 - offset,
                               "\nTema - %s - Classifica:\n", t->name);
    if (length == 0) {
        offset += (size_t)snprintf(buffer + offset, total_len + 1 - offset,
                                   "\tClassifica vuota\n");
    } else {
        for (int i = 0; i < length; i++) {
            ClientInfo* current_client = t->ranking.array[i];
            offset += (size_t)snprintf(buffer + offset, total_len + 1 - offset,
                                       "\t%d. %s, punteggio: %d\n",
                                       i + 1, current_client->username,
                                       current_client->score[theme_index]);
        }
    }
    snprintf(buffer + offset, total_len + 1 - offset, "\n");
    return buffer;
}

// restituisce in una stringa tutte le classifiche
// la dimensione del buffer viene calcolata esattamente
char* getRankings() {
    char *parts[NUMBER_THEMES];
    size_t total_len = 0;
    for (int i = 0; i < themes_created; i++) {
        parts[i] = getRanking(themes[i]);
        total_len += strlen(parts[i]);
    }
    char *buffer = malloc(total_len + 1);
    if (buffer == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    size_t offset = 0;
    buffer[0] = '\0';
    for (int i = 0; i < themes_created; i++) {
        size_t part_len = strlen(parts[i]);
        memcpy(buffer + offset, parts[i], part_len);
        offset += part_len;
        free(parts[i]);
    }
    buffer[offset] = '\0';
    return buffer;
}

// stampa i client che hanno completato il tema e il loro punteggio
void printThemeCompleted(Theme *t){
    printf("Quiz Tema - %s completato da:\n", t->name);
    int theme_index = getThemeIndex(t->name);
    int length = getArrayLength(&t->ranking);
    int completed_counter = 0;
    for(int i = 0; i < length; i++) {
        ClientInfo* current_client = t->ranking.array[i];
        if(current_client->themes[theme_index] != -1)
            continue;
        completed_counter++;
        printf("\t%d. %s, punteggio: %d\n", completed_counter, current_client->username, current_client->score[theme_index]);
    }
    if(length == 0 || completed_counter == 0){
        printf("\tNessun client ha ancora completato il tema\n");
    }
    printf("\n");
}


// per ogni tema stampa i client che hanno completato il tema e il loro punteggio
void printThemesCompleted() {
    for(int i = 0; i < NUMBER_THEMES; i++){
        Theme* current_theme = themes[i];
        printThemeCompleted(current_theme);
    }
}
