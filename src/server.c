#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include "../include/theme.h"
#include "../include/constants.h"
#include "../include/vector.h"
#include "../include/client-info.h"
#include "../include/msg-exchange.h"
#include "../include/state.h"


Theme *themes[NUMBER_THEMES];
int themes_created;
Vector clients;

static void disconnectClient(ClientInfo *client, fd_set *master) {
    int sock = client->socket;
    const char *name = (client->username[0] != '\0') ? client->username : "<unset>";
    if (sock >= 0) {
        close(sock);
        FD_CLR(sock, master);
    }
    printf("Il client %s si è disconnesso.\n", name);
    removeClientRankings(client);
    sortRankings();
    removeArray(&clients, client);
    freeClient(client);
}

int main(int argc, char** argv) {
    signal(SIGPIPE, SIG_IGN);

    int port = 1234;
    if (argc > 1) {
        port = atoi(argv[1]);
        if (port <= 0 || port > 65535) {
            fprintf(stderr, "Porta non valida: %s\n", argv[1]);
            return 1;
        }
    }

    createTheme("storia");
    createTheme("generale");
    createTheme("geografia");

    initArray(&clients);

    char recv_buffer[BUF_LEN];
    char send_buffer[BUF_LEN];

    recv_buffer[0] = '\0';
    send_buffer[0] = '\0';

    int ret, newfd, listener;
    socklen_t addrlen;

    fd_set master; // Set principale gestito dal programmatore con le macro
    fd_set read_fds; // Set di lettura gestito dalla select
    int fdmax; // Numero max di descrittori

    struct sockaddr_in sv_addr, cl_addr; // Indirizzo server

    /* Azzero i set */
    FD_ZERO(&master);
    FD_ZERO(&read_fds);
    listener = socket(AF_INET, SOCK_STREAM, 0); // socket bloccante
    if (listener < 0) {
        perror("Error on socket");
        exit(EXIT_FAILURE);
    }

    int opt = 1;
    if (setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("Error on setsockopt");
    }

    memset(&sv_addr, 0, sizeof(sv_addr));
    sv_addr.sin_family = AF_INET;
    // INADDR_ANY mette il server in ascolto su tutte le
    // interfacce (indirizzi IP) disponibili sul server
    sv_addr.sin_addr.s_addr = INADDR_ANY;
    sv_addr.sin_port = htons((uint16_t)port);
    ret = bind(listener, (struct sockaddr *)&sv_addr, sizeof(sv_addr));
    if (ret < 0) {
        perror("Error on bind");
        close(listener);
        exit(EXIT_FAILURE);
    }
    if (listen(listener, 10) < 0) {
        perror("Error on listen");
        close(listener);
        exit(EXIT_FAILURE);
    }
    FD_SET(listener, &master);  // Aggiungo il listener al set
    FD_SET(STDIN_FILENO, &master); // 0 is the file descriptor for stdin
    fdmax = (listener > STDIN_FILENO) ? listener : STDIN_FILENO; // Tengo traccia del maggiore
    int break_loop = 0;
    printf("Trivia Quiz\n");
    printf("++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++\n");
    printf("Temi\n");
    for(int i = 0; i < themes_created; i++){
        printf("%d - %s\n", (i+1), themes[i]->name);
    }
    for (;;) {
        if(break_loop)
            break;
        // print stuff
        printf("++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++\n");
        printArrayUsername(&clients);
        printRankings();
        printThemesCompleted();
        printf("++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++\n");
        recv_buffer[0] = '\0';
        send_buffer[0] = '\0';
        read_fds = master;      // read_fds sarà modificato dalla select
        ret = select(fdmax + 1, &read_fds, NULL, NULL, NULL);
        if (ret < 0) {
            if (errno == EINTR)
                continue;
            perror("Error on select");
            break;
        }
        // la select ha lasciato in read_fds solo i socket pronti in lettura
        for (int sock = 0; sock <= fdmax; sock++) {  // Scorro tutto il set
            if (FD_ISSET(sock, &read_fds)) { // Trovato un desc pronto
                if(sock == STDIN_FILENO){
                    if (!getLine(recv_buffer, sizeof(recv_buffer))) {
                        // EOF su stdin: rimuovo stdin dal set per evitare loop infinito
                        FD_CLR(STDIN_FILENO, &master);
                        continue;
                    }
                    if(strcmp(recv_buffer, "quit") == 0){
                        printf("Quitting\n");
                        break_loop = 1;
                    } else {
                        printf("Digitare: 'quit' per terminare il server\n");
                    }
                    continue;
                }
                if (sock == listener) {        // È il listener
                    addrlen = sizeof(cl_addr);
                    newfd = accept(listener, (struct sockaddr *)&cl_addr, &addrlen);
                    if (newfd < 0) {
                        perror("Error on accept");
                        continue;
                    }
                    if (newfd >= FD_SETSIZE) {
                        fprintf(stderr, "Too many open sockets (fd=%d)\n", newfd);
                        close(newfd);
                        continue;
                    }
                    FD_SET(newfd, &master); // Aggiungo il nuovo socket
                    if (newfd > fdmax) {
                        fdmax = newfd;
                    } // Aggiorno max
                } else {
                    // È un altro socket (non il listener)
                    int current_client_index = findArraySocket(&clients, sock);
                    ret = recv_msg(recv_buffer, sizeof(recv_buffer), sock);
                    if (ret < 0) {
                        if (current_client_index < 0) {
                            // Socket non registrato disconnesso: chiudo e rimuovo dal set
                            close(sock);
                            FD_CLR(sock, &master);
                            continue;
                        }
                        snprintf(recv_buffer, sizeof(recv_buffer), "%s", END_QUIZ_CMD);
                    }

                    // registro un nuovo client solo se questo socket non è già registrato
                    if (current_client_index < 0) {
                        if (strcmp(recv_buffer, "register") == 0) {
                            ClientInfo* new_client = createClient();
                            new_client->state = CHOOSING_NAME;
                            new_client->socket = sock;
                            insertArray(&clients, new_client);
                            snprintf(send_buffer, sizeof(send_buffer), "registered");
                            if (send_msg(send_buffer, sock) < 0) {
                                disconnectClient(new_client, &master);
                            }
                        } else {
                            fprintf(stderr, "Unexpected message from unregistered socket %d\n", sock);
                            close(sock);
                            FD_CLR(sock, &master);
                        }
                        continue;
                    }

                    ClientInfo* current_client = (ClientInfo*)clients.array[current_client_index];
                    // mando al client le classifiche se ha inviato show score
                    if(strcmp(recv_buffer, SHOW_SCORE_CMD) == 0) {
                        char *rankings = getRankings();
                        int send_ret = send_msg(rankings, sock);
                        free(rankings);
                        if (send_ret < 0) {
                            disconnectClient(current_client, &master);
                        }
                        continue;
                    }

                    // chiudo il socket ed elimino informazioni sul client se ha inviato endquiz
                    if(strcmp(recv_buffer, END_QUIZ_CMD) == 0) {
                        disconnectClient(current_client, &master);
                        continue;
                    }

                    // il client ha inviato il nome
                    if(current_client->state == CHOOSING_NAME) {
                        size_t name_len = strlen(recv_buffer);
                        if (name_len == 0 || name_len >= USERNAME_LEN) {
                            snprintf(send_buffer, sizeof(send_buffer), "name-invalid");
                        } else if (findArrayUsername(&clients, recv_buffer) == -1) {
                            snprintf(send_buffer, sizeof(send_buffer), "name-set");
                            setClientName(current_client, recv_buffer);
                            current_client->state = REQUEST_THEME;
                            printArrayUsername(&clients);
                        } else {
                            snprintf(send_buffer, sizeof(send_buffer), "name-taken");
                        }
                        if (send_msg(send_buffer, sock) < 0) {
                            disconnectClient(current_client, &master);
                        }
                        continue;
                    }

                    // il client ha richiesto i temi disponibili
                    if(current_client->state == REQUEST_THEME) {
                        int available_themes = countAvailableThemesForClient(current_client);
                        // mando al client il numero di temi che può ricevere
                        snprintf(send_buffer, sizeof(send_buffer), "%d", available_themes);
                        if (send_msg(send_buffer, sock) < 0) {
                            disconnectClient(current_client, &master);
                            continue;
                        }
                        int send_failed = 0;
                        for(int i = 0; i < themes_created; i++){
                            // non invio temi che ha già completato
                            if(current_client->themes[i] != 0)
                                continue;
                            snprintf(send_buffer, sizeof(send_buffer), "%s", themes[i]->name);
                            if (send_msg(send_buffer, sock) < 0) {
                                disconnectClient(current_client, &master);
                                send_failed = 1;
                                break;
                            }
                        }
                        if (!send_failed) {
                            current_client->state = CHOOSING_THEME;
                        }
                        continue;
                    }

                    // il client ha mandato il tema scelto
                    if(current_client->state == CHOOSING_THEME) {
                        // ottengo l'indice nell'array globale themes del tema scelto dal client
                        int theme_index = getThemeIndex(recv_buffer);
                        if (theme_index < 0 || current_client->themes[theme_index] != 0) {
                            fprintf(stderr, "Invalid or already completed theme requested: %s\n", recv_buffer);
                            snprintf(send_buffer, sizeof(send_buffer), "theme-invalid");
                            if (send_msg(send_buffer, sock) < 0) {
                                disconnectClient(current_client, &master);
                            }
                            continue;
                        }
                        // aggiorno il tema del client
                        Theme* current_theme = themes[theme_index];
                        setClientTheme(current_client, theme_index);
                        // aggiungo il client alla classifica del tema scelto
                        addClientThemeRanking(current_theme, current_client);
                        // aggiorno lo stato del client
                        current_client->state = ANSWERING;
                        current_client->question = 0;
                    }

                    if(current_client->state == ANSWERING) {
                        int current_theme_index = findClientTheme(current_client);
                        if (current_theme_index < 0) {
                            disconnectClient(current_client, &master);
                            continue;
                        }
                        // il client ha già risposto ad una domanda: controllo che la risposta sia corretta
                        // e informo il client
                        if(current_client->question > 0){
                            Theme* current_theme = themes[current_theme_index];
                            int current_question = current_client->question - 1;
                            if(isCorrectAnswer(current_theme_index, current_question, recv_buffer) > 0) {
                                current_client->score[current_theme_index]++;
                                snprintf(send_buffer, sizeof(send_buffer), "Risposta corretta");
                                sortRanking(current_theme);
                            } else {
                                snprintf(send_buffer, sizeof(send_buffer), "Risposta errata");
                            }
                            if (send_msg(send_buffer, sock) < 0) {
                                disconnectClient(current_client, &master);
                                continue;
                            }
                            // se il client ha risposto a tutte le domande aggiorno il vettore theme del client
                            // e ne aggiorno anche lo stato
                            if(current_client->question == NUMBER_QUESTIONS){
                                current_client->state = REQUEST_THEME;
                                completedClientTheme(current_client);
                                continue;
                            }
                        }
                        // mando al client la prossima domanda
                        snprintf(send_buffer, sizeof(send_buffer), "%s",
                                 themes[current_theme_index]->questions[current_client->question]);
                        if (send_msg(send_buffer, sock) < 0) {
                            disconnectClient(current_client, &master);
                            continue;
                        }
                        current_client->question++;
                        continue;
                    }
                }
            }
        }
    }
    // dealloco i client e il vector
    for(int i = 0; i < clients.used; i++){
        ClientInfo *client = (ClientInfo*)clients.array[i];
        if (client->socket >= 0) {
            close(client->socket);
        }
        freeClient(client);
    }
    freeArray(&clients);
    // dealloco i themes e il vector
    for(int i = 0; i < themes_created; i++){
        Theme* theme = themes[i];
        freeTheme(theme);
    }
    close(listener);
    printf("Shut Down\n");
    return 0;
}
