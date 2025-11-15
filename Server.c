#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <utmp.h>
#include <time.h>
#include <sys/file.h>
#include <signal.h>
#include <errno.h>

#define L_COMANDA_MAX 100
#define USERI_MAX 30
#define LUNGIME_USER_MAX 30
#define FISIER_CONFIG "config.txt"
#define FIFO_MASTER "fifo_cs_master"
#define MAX_SIZE 5000
#define LOCK_FILE "user_lock.txt"

typedef struct {
    int pid_client;
    char comanda[L_COMANDA_MAX];
} ClientRequest;

struct UserLogat {
    int pid;
    char username[LUNGIME_USER_MAX];
} Useri[USERI_MAX];

int numar_logati = 0;
char raspuns[MAX_SIZE];
char mesaj[MAX_SIZE];

int iau_lacat() {
    int lock_fd = open(LOCK_FILE, O_CREAT | O_WRONLY, 0666);
    if (lock_fd == -1) {
        perror("Eroare la deschiderea lock file");
        return -1;
    }
    if (flock(lock_fd, LOCK_EX) == -1) {
        perror("Eroare la blocarea lock file");
        close(lock_fd);
        return -1;
    }
    return lock_fd;
}

void dau_drumu_lacat(int lock_fd) {
    if (lock_fd != -1) {
        flock(lock_fd, LOCK_UN);
        close(lock_fd);
    }
}

void golesc_fisier(const char *nume_fisier) {
    FILE *f = fopen(nume_fisier, "w");
    if (f != NULL) fclose(f);
}

void save_users_to_file() {
    FILE *f = fopen("users.txt", "w");
    if (f == NULL) {
        perror("Eroare la salvarea userilor");
        return;
    }
    fprintf(f, "%d\n", numar_logati);
    for (int i = 0; i < numar_logati; i++) {
        fprintf(f, "%d %s\n", Useri[i].pid, Useri[i].username);
    }
    fclose(f);
}

void load_users_from_file() {
    FILE *f = fopen("users.txt", "r");
    if (f == NULL) {
        numar_logati = 0;
        return;
    }
    if (fscanf(f, "%d", &numar_logati) != 1) {
        numar_logati = 0;
        fclose(f);
        return;
    }
    for (int i = 0; i < numar_logati; i++) {
        if (fscanf(f, "%d %s", &Useri[i].pid, Useri[i].username) != 2) {
            numar_logati = i;
            break;
        }
    }
    fclose(f);
}

int user_cu_drepturi(const char *username) {
    FILE *f = fopen(FISIER_CONFIG, "r");
    if (f == NULL) {
        perror("Eroare la deschiderea fisierului de configurare");
        return -1;
    }
    char linie[100];
    while (fgets(linie, sizeof(linie), f)) {
        linie[strlen(linie) - 1] = '\0'; // elimin \n
        if (strcmp(linie, username) == 0) {
            fclose(f);
            return 1;
        }
    }
    fclose(f);
    return 0;
}

int este_logat(int pid_client) {
    load_users_from_file();
    for (int i = 0; i < numar_logati; i++) {
        if (Useri[i].pid == pid_client) return 1;
    }
    return 0;
}

int user_deja_logat(const char *username) {
    for (int i = 0; i < numar_logati; i++) {
        if (strcmp(Useri[i].username, username) == 0) return 1;
    }
    return 0;
}

const char* user_pid(int pid_client) {
    load_users_from_file();
    for (int i = 0; i < numar_logati; i++) {
        if (Useri[i].pid == pid_client) return Useri[i].username;
    }
    return NULL;
}


   //in pipe_rasp_fd am unde trimit catre server iar req e trimis de la server prin pipe
void executa_login(int pipe_rasp_fd, ClientRequest req) {
    char raspuns_local[MAX_SIZE];
    raspuns_local[0] = '\0';

    char username[20];
    username[0] = '\0';
    if (strlen(req.comanda) >= 8) {
        sscanf(req.comanda + 8, "%s", username);
    }

    int lock_fd = iau_lacat();
    if (lock_fd == -1) {
        sprintf(raspuns_local, "[SERVER]Eroare la blocarea sistemului.\n");
        write(pipe_rasp_fd, raspuns_local, strlen(raspuns_local) + 1);
        close(pipe_rasp_fd);
        exit(1);
    }

    load_users_from_file();

    if (user_deja_logat(username)) {
        sprintf(raspuns_local, "[SERVER]Eroare: User %s este deja logat in sistem.\n", username);
    } else if (este_logat(req.pid_client)) {
        const char *u = user_pid(req.pid_client);
        sprintf(raspuns_local, "[SERVER]Eroare: Esti deja logat ca %s.\n", u ? u : "necunoscut");
    } else {
        int rezultat = user_cu_drepturi(username);
        if (rezultat == 1) {
            if (user_deja_logat(username)) {
                sprintf(raspuns_local, "[SERVER]Eroare: User %s este deja logat in sistem.\n", username);
            } else {
                Useri[numar_logati].pid = req.pid_client;
                strncpy(Useri[numar_logati].username, username, LUNGIME_USER_MAX - 1);
                Useri[numar_logati].username[LUNGIME_USER_MAX - 1] = '\0';
                numar_logati++;
                save_users_to_file();
                sprintf(raspuns_local, "[SERVER]User %s s-a conectat cu succes.\n", username);
                printf("[SERVER] User %s s-a conectat. Utilizatori logati: %d\n", username, numar_logati);
            }
        } else if (rezultat == 0) {
            sprintf(raspuns_local, "[SERVER]User %s nu are drepturi de acces.\n", username);
        } else {
            sprintf(raspuns_local, "[SERVER]Eroare la verificarea userului.\n");
        }
    }

    
    write(pipe_rasp_fd, raspuns_local, strlen(raspuns_local) + 1);
    dau_drumu_lacat(lock_fd);
    close(pipe_rasp_fd);
    exit(0);
}


void executa_get_logged_users(int sock_fd, ClientRequest req) {
    char raspuns_local[MAX_SIZE];
    raspuns_local[0] = '\0';

    if (!este_logat(req.pid_client)) {
        sprintf(raspuns_local, "[SERVER]Trebuie sa fii autentificat pentru a folosi aceasta comanda.\n");
    } else {
        struct utmp *entry;
        setutent();
        while ((entry = getutent()) != NULL) {
            if (entry->ut_type == USER_PROCESS) {
                char linie[1000];
                sprintf(linie, "User: %s | TTY: %s | Host: %s | Time : %s",
                        entry->ut_user, entry->ut_line, entry->ut_host,
                        ctime((time_t *)&entry->ut_tv.tv_sec));
                if (strlen(raspuns_local) + strlen(linie) < MAX_SIZE - 1)
                    strcat(raspuns_local, linie);
            }
        }
        endutent();
    }

    write(sock_fd, raspuns_local, strlen(raspuns_local) + 1);
    close(sock_fd);
    exit(0);
}

// la asta fac la fel ca la login
void executa_get_proc_info(int pipe_rasp_fd, ClientRequest req) {
    char raspuns_local[MAX_SIZE];
    raspuns_local[0] = '\0';

    if (!este_logat(req.pid_client)) {
        sprintf(raspuns_local, "[SERVER]Trebuie sa fii autentificat pentru a folosi aceasta comanda.\n");
    } else {
        int pid_val = 0;
        if (strlen(req.comanda) >= 16) {
            sscanf(req.comanda + 16, "%d", &pid_val);
        }
        char cale[64];
        sprintf(cale, "/proc/%d/status", pid_val);
        FILE *f = fopen(cale, "r");
        if (!f) {
            sprintf(raspuns_local, "[SERVER]Nu s-a putut deschide %s\n", cale);
        } else {
            char linie[256];
            while (fgets(linie, sizeof(linie), f)) {
                if (strncmp(linie, "Name:", 5) == 0 ||
                    strncmp(linie, "State:", 6) == 0 ||
                    strncmp(linie, "PPid:", 5) == 0 ||
                    strncmp(linie, "Uid:", 4) == 0 ||
                    strncmp(linie, "VmSize:", 7) == 0) {
                    if (strlen(raspuns_local) + strlen(linie) < MAX_SIZE - 1)
                        strcat(raspuns_local, linie);
                }
            }
            fclose(f);
            if (strlen(raspuns_local) == 0)
                sprintf(raspuns_local, "[SERVER]PID %d nu exista sau nu are informatii disponibile.\n", pid_val);
        }
    }

    write(pipe_rasp_fd, raspuns_local, strlen(raspuns_local) + 1);
    close(pipe_rasp_fd);
    exit(0);
}


void executa_message(const char *comanda, int pid_client) {
    char destinatar[LUNGIME_USER_MAX], text[MAX_SIZE], text_final[2*MAX_SIZE];
    int i = 8, j = 0;

    while (comanda[i] != '\0' && comanda[i] != '-' && j < LUNGIME_USER_MAX - 1) {
        destinatar[j++] = comanda[i++]; 
    }
    destinatar[j] = '\0';
    if (comanda[i] == '-') i++;
    if (strlen(comanda) > i)
        strncpy(text, comanda + i, MAX_SIZE - 1);
    else
        text[0] = '\0';
    text[MAX_SIZE - 1] = '\0';

    if (!este_logat(pid_client)) {
        sprintf(raspuns, "[SERVER]Trebuie sa fii autentificat pentru a trimite mesaje.\n");
        char fifo_sender[64];
        sprintf(fifo_sender, "fifo_client_%d", pid_client);
        int fd_sender = open(fifo_sender, O_WRONLY);
        if (fd_sender >= 0) {
            write(fd_sender, raspuns, strlen(raspuns) + 1);
            close(fd_sender);
        }
        return;
    }

    load_users_from_file();
    int pid_dest = -1;
    for (int k = 0; k < numar_logati; k++) {
        if (strcmp(Useri[k].username, destinatar) == 0) {
            pid_dest = Useri[k].pid;
            break;
        }
    }
    if (pid_dest == -1) {
        sprintf(raspuns, "[SERVER]Userul %s nu este logat in sistem.\n", destinatar);
        char fifo_sender[64];
        sprintf(fifo_sender, "fifo_client_%d", pid_client);
        int fd_sender = open(fifo_sender, O_WRONLY);
        if (fd_sender >= 0) {
            write(fd_sender, raspuns, strlen(raspuns) + 1);
            close(fd_sender);
        }
        return;
    }
    const char *expeditor = user_pid(pid_client);
    sprintf(text_final, "[MESAJ de la %s]: %s", expeditor , text);
    char fifo_dest[64];
    sprintf(fifo_dest, "fifo_msg_%d", pid_dest);
    int fd_dest = open(fifo_dest, O_WRONLY);
    if (fd_dest >= 0) {
        write(fd_dest, text_final, strlen(text_final) + 1);
        close(fd_dest);
    }

    sprintf(raspuns, "[SERVER]Mesaj trimis catre %s.\n", destinatar);
    char fifo_sender[64];
    sprintf(fifo_sender, "fifo_client_%d", pid_client);
    int fd_sender = open(fifo_sender, O_WRONLY);
    if (fd_sender >= 0) {
        write(fd_sender, raspuns, strlen(raspuns) + 1);
        close(fd_sender);
    }
}

int main() {
    golesc_fisier("users.txt");
    golesc_fisier("comenzi.txt");

    int fd_master;
    char buffer[MAX_SIZE], comanda[L_COMANDA_MAX];
    char fifo_client[64];
    pid_t pid_client, pid_fiu;

    if (access(FIFO_MASTER, F_OK) == -1) {
        if (mkfifo(FIFO_MASTER, 0666) == -1 && errno != EEXIST) {
            perror("Eroare la crearea FIFO_MASTER");
            return 1;
        }
    }

    printf("[SERVER] Pornit. Astept clienti...\n");

    while (1) {
        fd_master = open(FIFO_MASTER, O_RDONLY);
        if (fd_master < 0) {
            perror("Eroare la deschiderea FIFO_MASTER");
            sleep(1);
            continue;
        }

        int r = read(fd_master, buffer, sizeof(buffer) - 1);
        close(fd_master);
        if (r <= 0) {
            continue;
        }
        buffer[r] = '\0';

        if (sscanf(buffer, "%d %[^\n]", &pid_client, comanda) < 1) {
            continue;
        }

        sprintf(fifo_client, "fifo_client_%d", pid_client);
        printf("[SERVER] Am primit de la PID %d: %s\n", pid_client, comanda);
        FILE* fd_comenzi = fopen("comenzi.txt", "a");
        if (fd_comenzi) {
            fprintf(fd_comenzi, "Client PID %d: %s\n", pid_client, comanda);
            fclose(fd_comenzi);
        }
        raspuns[0] = '\0';

        if (strncmp(comanda, "logout", 6) == 0) {
            int lock_fd = iau_lacat();
            if (lock_fd != -1) {
                load_users_from_file();
                if (!este_logat(pid_client)) {
                    sprintf(raspuns, "[SERVER]Nu esti logat.\n");
                } else {
                    const char *usr = user_pid(pid_client);
                    for (int i = 0; i < numar_logati; i++) {
                        if (Useri[i].pid == pid_client) {
                            for (int j = i; j < numar_logati - 1; j++) Useri[j] = Useri[j+1];
                            numar_logati--;
                            break;
                        }
                    }
                    save_users_to_file();
                    sprintf(raspuns, "[SERVER]User %s s-a deconectat cu succes.\n", usr ? usr : "necunoscut");
                }
                dau_drumu_lacat(lock_fd);
            } else {
                sprintf(raspuns, "[SERVER]Eroare la blocarea sistemului.\n");
            }

            int fd_raspuns = open(fifo_client, O_WRONLY);
            if (fd_raspuns >= 0) {
                write(fd_raspuns, raspuns, strlen(raspuns) + 1);
                close(fd_raspuns);
            }
        }
        else if (strncmp(comanda,"quit",4) == 0) {
            int lock_fd = iau_lacat();
            if (lock_fd != -1) {
                load_users_from_file();
                if (este_logat(pid_client)) {
                    const char *usr = user_pid(pid_client);
                    for (int i = 0; i < numar_logati; i++) {
                        if (Useri[i].pid == pid_client) {
                            for (int j = i; j < numar_logati - 1; j++) Useri[j] = Useri[j+1];
                            numar_logati--;
                            break;
                        }
                    }
                    save_users_to_file();
                    sprintf(raspuns, "[SERVER]User %s s-a deconectat (quit).\n", usr ? usr : "necunoscut");
                } else {
                    sprintf(raspuns, "[SERVER]Clientul %d a inchis conexiunea.\n", pid_client);
                }
                dau_drumu_lacat(lock_fd);
            } else {
                sprintf(raspuns, "[SERVER]Eroare la blocarea sistemului.\n");
            }

            int fd_raspuns = open(fifo_client, O_WRONLY);
            if (fd_raspuns >= 0) {
                write(fd_raspuns, raspuns, strlen(raspuns) + 1);
                close(fd_raspuns);
            }
        }

        else if (strncmp(comanda, "login : ", 8) == 0) {
            int pipe_cerere[2], pipe_rasp[2];
            if (pipe(pipe_cerere) < 0 || pipe(pipe_rasp) < 0) {
                perror("Eroare la crearea pipe-urilor");
                continue;
            }

            pid_fiu = fork();
            if (pid_fiu < 0) {
                perror("Eroare la fork");
                close(pipe_cerere[0]); close(pipe_cerere[1]);
                close(pipe_rasp[0]); close(pipe_rasp[1]);
                continue;
            }

            if (pid_fiu == 0) {
                
                close(pipe_cerere[1]);
                close(pipe_rasp[0]);

                ClientRequest req;
                read(pipe_cerere[0], &req, sizeof(req));
                close(pipe_cerere[0]);

                executa_login(pipe_rasp[1], req);
                
            } else {
                
                close(pipe_cerere[0]);
                close(pipe_rasp[1]);

                ClientRequest req;
                req.pid_client = pid_client;
                req.comanda[0] = '\0';
                strncpy(req.comanda, comanda, sizeof(req.comanda) - 1);

                write(pipe_cerere[1], &req, sizeof(req));
                close(pipe_cerere[1]);
                waitpid(pid_fiu, NULL, 0);
                int bytes_read = read(pipe_rasp[0], raspuns, sizeof(raspuns) - 1);
                close(pipe_rasp[0]);
                

                if (bytes_read > 0) {
                    raspuns[bytes_read] = '\0';
                } else {
                    raspuns[0] = '\0';
                }

                int fd_raspuns = open(fifo_client, O_WRONLY);
                if (fd_raspuns >= 0) {
                    write(fd_raspuns, raspuns, strlen(raspuns) + 1);
                    close(fd_raspuns);
                }
            }
        }

        else if (strncmp(comanda, "get-logged-users", 16) == 0) {
            
            int sv[2];
            if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) < 0) {
                perror("Eroare la socketpair");
                continue;
            }

            pid_fiu = fork();
            if (pid_fiu < 0) {
                perror("Eroare la fork");
                close(sv[0]); close(sv[1]);
                continue;
            }

            if (pid_fiu == 0) {
                close(sv[1]);
                ClientRequest req;
                read(sv[0], &req, sizeof(req));
                executa_get_logged_users(sv[0], req);
            } else {
                
                close(sv[0]);
                ClientRequest req;
                req.pid_client = pid_client;
                req.comanda[0] = '\0';
                strncpy(req.comanda, comanda, sizeof(req.comanda) - 1);
                write(sv[1], &req, sizeof(req));
                waitpid(pid_fiu, NULL, 0);
                int bytes_read = read(sv[1], raspuns, sizeof(raspuns) - 1);
                close(sv[1]);
                

                if (bytes_read > 0) raspuns[bytes_read] = '\0';
                else raspuns[0] = '\0';

                int fd_raspuns = open(fifo_client, O_WRONLY);
                if (fd_raspuns >= 0) {
                    write(fd_raspuns, raspuns, strlen(raspuns) + 1);
                    close(fd_raspuns);
                }
            }
        }

        else if (strncmp(comanda, "get-proc-info : ", 16) == 0) {
            int pipe_cerere[2], pipe_rasp[2];
            if (pipe(pipe_cerere) < 0 || pipe(pipe_rasp) < 0) {
                perror("Eroare la crearea pipe-urilor");
                continue;
            }

            pid_fiu = fork();
            if (pid_fiu < 0) {
                perror("Eroare la fork");
                close(pipe_cerere[0]); close(pipe_cerere[1]);
                close(pipe_rasp[0]); close(pipe_rasp[1]);
                continue;
            }

            if (pid_fiu == 0) {
                close(pipe_cerere[1]);
                close(pipe_rasp[0]);

                ClientRequest req;
                read(pipe_cerere[0], &req, sizeof(req));
                close(pipe_cerere[0]);
                executa_get_proc_info(pipe_rasp[1], req);
            } else {
                close(pipe_cerere[0]);
                close(pipe_rasp[1]);

                ClientRequest req;
                req.pid_client = pid_client;
                req.comanda[0] = '\0';
                strncpy(req.comanda, comanda, sizeof(req.comanda) - 1);

                write(pipe_cerere[1], &req, sizeof(req));
                close(pipe_cerere[1]);
                waitpid(pid_fiu, NULL, 0);
                int bytes_read = read(pipe_rasp[0], raspuns, sizeof(raspuns) - 1);
                close(pipe_rasp[0]);
                

                if (bytes_read > 0) raspuns[bytes_read] = '\0';
                else raspuns[0] = '\0';

                int fd_raspuns = open(fifo_client, O_WRONLY);
                if (fd_raspuns >= 0) {
                    write(fd_raspuns, raspuns, strlen(raspuns) + 1);
                    close(fd_raspuns);
                }
            }
        }

        else if (strncmp(comanda, "message-", 8) == 0) {
            executa_message(comanda, pid_client);
        }

        else {
            sprintf(raspuns, "[SERVER]Comanda necunoscuta: %s\n", comanda);
            int fd_raspuns = open(fifo_client, O_WRONLY);
            if (fd_raspuns >= 0) {
                write(fd_raspuns, raspuns, strlen(raspuns) + 1);
                close(fd_raspuns);
            }
        }
    }

    unlink(FIFO_MASTER);
    return 0;
}
