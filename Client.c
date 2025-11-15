#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <signal.h>
#include <sys/wait.h>

#define L_COMANDA_MAX 100
#define FIFO_MASTER "fifo_cs_master"
#define MAX_SIZE 1024

void handle_exit(int sig) {
    exit(0);
}

int main() {
    char comanda[L_COMANDA_MAX];
    char raspuns[MAX_SIZE];
    char fifo_client[64], fifo_msg[64], buffer[MAX_SIZE];
    int fd_master, fd_client;
    pid_t pid = getpid();

    sprintf(fifo_client, "fifo_client_%d", pid);
    sprintf(fifo_msg, "fifo_msg_%d", pid);

    mkfifo(fifo_client, 0666);
    mkfifo(fifo_msg, 0666);

    printf("[CLIENT %d] Conectat la server.\n", pid);
    printf("Comenzi disponibile:\n");
    printf(" - login : <username>\n - logout\n - get-logged-users\n - get-proc-info : <pid>\n - message-<user>-<text>\n - quit\n");
    // fac copil care citeste mesajele
    pid_t pid_msg = fork();
    if (pid_msg == 0) {
        signal(SIGTERM, handle_exit);
        while (1) {
            int fd_msg = open(fifo_msg, O_RDONLY);
            if (fd_msg < 0) exit(0);
            char msg[MAX_SIZE];
            int n = read(fd_msg, msg, sizeof(msg) - 1);
            if (n > 0) {
                msg[n] = '\0';
                printf("\n%s\n[CLIENT] ", msg);
                fflush(stdout);
            }
            close(fd_msg);
        }
        exit(0);
    }

    while (1) {
        printf("[CLIENT] ");
        fflush(stdout);

        if (!fgets(comanda, sizeof(comanda), stdin))
            break;

        comanda[strlen(comanda)-1] = '\0';
        if (strlen(comanda) == 0)
            continue;

        sprintf(buffer, "%d %s", pid, comanda);

        fd_master = open(FIFO_MASTER, O_WRONLY);
        if (fd_master == -1) {
            perror("Eroare la deschiderea FIFO_MASTER");
            break;
        }
        write(fd_master, buffer, strlen(buffer) + 1);
        close(fd_master);

        fd_client = open(fifo_client, O_RDONLY);
        if (fd_client == -1) {
            perror("Eroare la deschiderea fifo_client");
            break;
        }

        int bytes_read = read(fd_client, raspuns, sizeof(raspuns) - 1);
        close(fd_client);
        if (bytes_read > 0) {
            raspuns[bytes_read] = '\0';
            printf("%s", raspuns);
        }
        if (strncmp(comanda, "quit", 4) == 0) {
            kill(pid_msg, SIGTERM);
            waitpid(pid_msg, NULL, 0);
            break;
        }
    }

    unlink(fifo_client);
    unlink(fifo_msg);
    printf("[CLIENT %d] Inchis.\n", pid);

    return 0;
}
