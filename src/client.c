#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <signal.h>

#include "../include/constants.h"
#include "../include/state.h"
#include "../include/client-messages.h"
#include "../include/msg-exchange.h"

// contiene il nome dei temi inviati dal server
char* theme_names[NUMBER_THEMES];
// contiene il numero di temi inviati dal server
int number_themes;

int main(int argc, char** argv) {
    signal(SIGPIPE, SIG_IGN);
    // indice tema attivo
    int active_theme = -1;
    // domanda a cui il client sta rispondendo
    int question = 0;

    State state = UNREGISTERED;

    // oggetto per la gestione dei messaggi stampati all'utente
    Cmess cmess;

    createThemeNames();

    int choice;
    char recv_buffer[BUF_LEN];
    char send_buffer[BUF_LEN];
    // memorizza l'ultima domanda mandata dal server nel caso in cui
    // il client stia rispondendo alle domande
    char last_question[BUF_LEN];

    recv_buffer[0] = '\0';
    send_buffer[0] = '\0';
    last_question[0] = '\0';

    int ret;
    int sd = -1;
    struct sockaddr_in server_addr; // Struttura per il server
    /* Indirizzo e porta del server */
    const char *ip = "127.0.0.1";
    int porta = 1234;
    if (argc > 1) {
        porta = atoi(argv[1]);
        if (porta <= 0 || porta > 65535) {
            fprintf(stderr, "Porta non valida: %s\n", argv[1]);
            freeThemeNames();
            return 1;
        }
    }

    for(;;) {

        send_buffer[0] = '\0';

        if(state == UNREGISTERED){

            // stampo il messaggio di greeting
            loadCmessGreeting(&cmess);
            showCmess(&cmess);

            if (!getLine(send_buffer, sizeof(send_buffer))) {
                printf("Quitting\n");
                break;
            }
            choice = atoi(send_buffer);

            if(choice != 1 && choice != 2){
                printf("Input non valido\n");
                continue;
            }

            if (choice != 1) {
                printf("Quitting\n");
                break;
            }

            // se il client ha scelto 1 mi connetto al server
            sd = socket(AF_INET, SOCK_STREAM, 0);
            if (sd < 0) {
                perror("Errore sulla socket");
                freeThemeNames();
                return 1;
            }
            /* Creazione indirizzo del server */
            memset(&server_addr, 0, sizeof(server_addr)); // Pulizia
            server_addr.sin_family = AF_INET;
            server_addr.sin_port = htons((uint16_t)porta);
            inet_pton(AF_INET, ip, &server_addr.sin_addr);
            ret = connect(sd, (struct sockaddr *)&server_addr, sizeof(server_addr));
            if (ret == -1) {
                perror("Errore sulla connect");
                close(sd);
                freeThemeNames();
                return 1;
            }
            snprintf(send_buffer, sizeof(send_buffer), "register");
        }

        else if(state == REQUEST_THEME) {
            snprintf(send_buffer, sizeof(send_buffer), "what-themes");
        }

        else {  // copre i seguenti stati: CHOOSING_NAME, CHOOSING_THEME, ANSWERING, comandi
            if (!getLine(send_buffer, sizeof(send_buffer))) {
                printf("Quitting\n");
                break;
            }
        }

        // se sto rispondendo ad una domanda incremento il contatore
        if(state == ANSWERING && strcmp(send_buffer, SHOW_SCORE_CMD) != 0 && strcmp(send_buffer, END_QUIZ_CMD) != 0)
            question++;

        // se sto scegliendo il tema copio in send_buffer il nome del tema e non l'indice dato che l'array del server
        // potrebbe contenere più temi e quindi gli indici potrebbero non coincidere
        if(state == CHOOSING_THEME && strcmp(send_buffer, END_QUIZ_CMD) != 0 && strcmp(send_buffer, SHOW_SCORE_CMD) != 0) {
            active_theme = atoi(send_buffer);
            active_theme--;
            if(active_theme < 0 || active_theme >= number_themes) {
                printf("Input non valido\n");
                continue;
            }
            snprintf(send_buffer, sizeof(send_buffer), "%s", theme_names[active_theme]);
            state = ANSWERING;
        }

        recv_buffer[0] = '\0';
        ret = send_msg(send_buffer, sd);

        if(ret < 0){
            printf("Server si è disconnesso\n");
            break;
        }

        // se il client ha mandato endquiz riparto come UNREGISTERED
        if(strcmp(send_buffer, END_QUIZ_CMD) == 0){
            question = 0;
            active_theme = -1;
            state = UNREGISTERED;
            last_question[0] = '\0';
            resetThemeNames();
            close(sd);
            sd = -1;
            continue;
        }

        // se ho richiesto le classifiche ricevo un messaggio allocato dinamicamente
        if(strcmp(send_buffer, SHOW_SCORE_CMD) == 0){
            char *score_buf = recv_msg_alloc(sd, UINT16_MAX);
            if (score_buf == NULL) {
                printf("Server si è disconnesso\n");
                break;
            }
            printf("%s\n", score_buf);
            free(score_buf);
        } else {
            ret = recv_msg(recv_buffer, sizeof(recv_buffer), sd);
            if(ret < 0){
                printf("Server si è disconnesso\n");
                break;
            }
        }

        if (state == UNREGISTERED) {
            if (strcmp(recv_buffer, "registered") == 0) {
                printf("Client registered\n");
                state = CHOOSING_NAME;
                loadCmessUsername(&cmess);
                showCmess(&cmess);
            } else {
                printf("Risposta inattesa dal server\n");
                break;
            }
            continue;
        }

        if (state == CHOOSING_NAME) {
            if (strcmp(send_buffer, SHOW_SCORE_CMD) == 0) {
                loadCmessUsername(&cmess);
                showCmess(&cmess);
                continue;
            }
            if (strcmp(recv_buffer, "name-taken") == 0) {
                printf("Username Taken\n");
                continue;
            }
            if (strcmp(recv_buffer, "name-invalid") == 0) {
                printf("Username non valido (usa 1-%d caratteri)\n", USERNAME_LEN - 1);
                continue;
            }
            if (strcmp(recv_buffer, "name-set") == 0) {
                printf("Username Set\n");
                state = REQUEST_THEME;
                continue;
            }
            loadCmessUsername(&cmess);
            showCmess(&cmess);
            continue;
        }

        // se lo stato è REQUEST_THEME faccio altre recv_msg dato che il server
        // mi sta inviando i nomi dei temi
        if(state == REQUEST_THEME) {
            number_themes = atoi(recv_buffer);
            if (number_themes < 0 || number_themes > NUMBER_THEMES) {
                printf("Numero di temi non valido dal server\n");
                break;
            }
            int disconnected = 0;
            // riempio il vettore theme_names con i nomi che il server mi invia
            for(int i = 0; i < number_themes; i++){
                ret = recv_msg(recv_buffer, sizeof(recv_buffer), sd);
                if(ret < 0) {
                    disconnected = 1;
                    break;
                }
                snprintf(theme_names[i], BUF_LEN, "%s", recv_buffer);
            }
            if (disconnected) {
                printf("Server si è disconnesso\n");
                break;
            }
            state = CHOOSING_THEME;
        }

        // stampo i temi disponibili inviati dal server
        if(state == CHOOSING_THEME) {
            loadCmessThemes(&cmess);
            showCmess(&cmess);
            continue;
        }

        // sto rispondendo alle domande
        if(state == ANSWERING) {
            // se non ho mandato show score allora ho mandato
            // la scelta del tema o la risposta ad una domanda
            if(strcmp(send_buffer, SHOW_SCORE_CMD) != 0){
                // se question == 0 in recv_buffer c'è la prima domanda (o theme-invalid)
                if(question == 0){
                    if (strcmp(recv_buffer, "theme-invalid") == 0) {
                        printf("Tema non valido\n");
                        state = CHOOSING_THEME;
                        active_theme = -1;
                        loadCmessThemes(&cmess);
                        showCmess(&cmess);
                        continue;
                    }
                    snprintf(last_question, sizeof(last_question), "%s", recv_buffer);
                }
                // in recv_buffer c'è l'esito della risposta precedente
                // lo stampo e faccio un'altra recv_msg per ottenere la domanda successiva
                else{
                    printf("%s\n", recv_buffer);
                    // se ho finito il tema faccio nuovamente la richiesta dei temi
                    if(question == NUMBER_QUESTIONS){   // tema completato
                        state = REQUEST_THEME;
                        question = 0;
                        active_theme = -1;
                        printf("Tema Completato!\n");
                        resetThemeNames();
                        continue;
                    }
                    // ricevo prossima domanda e la salvo in last_question
                    ret = recv_msg(recv_buffer, sizeof(recv_buffer), sd);
                    if (ret < 0) {
                        printf("Server si è disconnesso\n");
                        break;
                    }
                    snprintf(last_question, sizeof(last_question), "%s", recv_buffer);
                }
            }
            // stampo domanda ricevuta
            loadCmessQuestion(&cmess, active_theme);
            showCmess(&cmess);
            printf("%s", last_question);
        }
    }

    if (sd >= 0) {
        close(sd);
    }
    freeThemeNames();
    printf("Shut down\n");
    return 0;
}
