#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include <sys/wait.h>
#include <errno.h>
#include <time.h>

#define MAX_RES 3
#define TIMEOUT 150

typedef struct {
    long mtype; // 1
    int zamowienie_id;
    int zasoby[MAX_RES];
} OrderMsg;

typedef struct {
    long mtype; // 2
    int order_id;
    int total_GLD;
} CompletedMsg;

typedef struct {
    long mtype; // 999
    int whichWarehouse;
} WarehouseDoneMsg;

typedef struct {
    int stock[MAX_RES];
    int cost[MAX_RES];
    int earned_gld;
} Warehouse;

static struct sembuf opP[1] = {{0, -1, 0}};  // blokowanie
static struct sembuf opV[1] = {{0, +1, 0}};  // zwalnianie

void kurier_proces(int msg_queue_id, Warehouse *wh, int semid)
{
    time_t last_order_time = time(NULL);

    while (1) {
        OrderMsg order;
        ssize_t ret = msgrcv(msg_queue_id, &order, sizeof(OrderMsg)-sizeof(long),
                             1, IPC_NOWAIT);
        if (ret == -1) {
            if (errno == ENOMSG) {
                if ((time(NULL) - last_order_time) > TIMEOUT) {
                    printf("[Kurier %d] czekal 150s bez zamówienia, wybral wolnosc.\n", getpid());
                    exit(EXIT_SUCCESS); // 1 z 2 zakonczen kuriera
                }
                usleep(200000);
                continue;
            } else {
                perror("msgrcv kurier");
                exit(EXIT_FAILURE);
            }
        }
        last_order_time = time(NULL);

        printf("[Kurier %d] Otrzymal zamówienie ID=%d: A=%d, B=%d, C=%d\n",
               getpid(),
               order.zamowienie_id,
               order.zasoby[0], order.zasoby[1], order.zasoby[2]);

        // zmniejsz (zamykaj) semafor - sekcja krytyczna, proba zajecia pamieci
        if (semop(semid, opP, 1) == -1) {
            perror("semop P");
            exit(EXIT_FAILURE);
        }

        int can_fulfill = 1;
        int total_cost = 0;
        for (int i = 0; i < MAX_RES; i++) {
            if (wh->stock[i] < order.zasoby[i]) {
                can_fulfill = 0;
                break;
            }
            total_cost += order.zasoby[i] * wh->cost[i];
        }

        if (can_fulfill) {
            for (int i = 0; i < MAX_RES; i++) {
                wh->stock[i] -= order.zasoby[i];
            }
            wh->earned_gld += total_cost;
        }

        // Zwolnij (podnies) semafor, zwalniamy pamiec
        if (semop(semid, opV, 1) == -1) {
            perror("semop V");
            exit(EXIT_FAILURE);
        }

        if (!can_fulfill) {
            printf("[Kurier %d] nie mogl zrealizowac zamowienia %d (brak surowca). Kurier skonczyl ze soba.\n",
                   getpid(), order.zamowienie_id);
            exit(EXIT_FAILURE); // 1 z 2 zakonczen kuriera
        }

        CompletedMsg done;
        done.mtype    = 2;
        done.order_id = order.zamowienie_id;
        done.total_GLD = total_cost;

        if (msgsnd(msg_queue_id, &done, sizeof(CompletedMsg)-sizeof(long), 0) == -1) {
            perror("msgsnd CompletedMsg");
            exit(EXIT_FAILURE);
        }

        printf("[Kurier %d] zrealizowal zamowienie %d. Koszt=%d\n",
               getpid(), order.zamowienie_id, total_cost);

        usleep(200000);
    }
}

int main(int argc, char *argv[]){
    if (argc != 3){
        printf("Podano zla ilosc argumentow w ilosci %d, a ma byc 5\n", argc-1);
        exit(EXIT_FAILURE);
    }

    key_t queue_key = (key_t)atoi(argv[2]);
    int msg_queue_id = msgget(queue_key, IPC_CREAT | 0666);
    if (msg_queue_id == -1) {
        perror("msgget");
        exit(EXIT_FAILURE);
    }

    char wynik[256];
    int plik_d = open(argv[1], O_RDONLY);
    int czytaj = read(plik_d, wynik, 50); //43

    // printf("%d\n", czytaj);
    // printf("%s", wynik);
    wynik[czytaj] = '\0';
    char korektor[] = " ,:";
    char* spis = strtok(wynik, korektor);
    char* tester;
    int ilosc, cena, test, i;
    int stockA, costA, stockB, costB, stockC, costC;
    while (spis != NULL) //sprawdzarka poprawnosci
    {  
        // printf("%s\n", spis);
        // printf("%d\n", atoi(spis));
        // printf("%s\n", spis);
        char rodzaj = spis[strlen(spis)-1];
        if (rodzaj == 'A'){
            spis = strtok(NULL, korektor);
            test = strtol(spis, &tester, 10);
            if (*tester != '\0'){
                printf("Wpisano zla wartosc ilosci zasobu A\n");
                exit(EXIT_FAILURE);
            }
            stockA = atoi(spis);
            spis = strtok(NULL, korektor);
            test = strtol(spis, &tester, 10);
            if (strcmp(tester, "G") != 0){
                printf("Wpisano zla wartosc ceny zasobu A\n");
                exit(EXIT_FAILURE);
            }
            costA = atoi(spis);
            //printf("Rodzaj: %c, ilosc: %d, wartosc: %d\n", rodzaj, ilosc, cena);
        }
        else if (rodzaj == 'B'){
            spis = strtok(NULL, korektor);
            test = strtol(spis, &tester, 10);
            if (*tester != '\0'){
                printf("Wpisano zla wartosc ilosci zasobu B\n");
                exit(EXIT_FAILURE);
            }
            stockB = atoi(spis);
            spis = strtok(NULL, korektor);
            test = strtol(spis, &tester, 10);
            if (strcmp(tester, "G") != 0){
                printf("Wpisano zla wartosc ceny zasobu B\n");
                exit(EXIT_FAILURE);
            }
            costB = atoi(spis);
            //printf("Rodzaj: %c, ilosc: %d, wartosc: %d\n", rodzaj, ilosc, cena);
        }
        else if (rodzaj == 'C'){
            spis = strtok(NULL, korektor);
            test = strtol(spis, &tester, 10);
            if (*tester != '\0'){
                printf("Wpisano zla wartosc ilosci zasobu C\n");
                exit(EXIT_FAILURE);
            }
            stockC = atoi(spis);
            spis = strtok(NULL, korektor);
            test = strtol(spis, &tester, 10);
            if (strcmp(tester, "G\n") == 0){
                printf("Wpisano zla wartosc ceny zasobu C\n");
                exit(EXIT_FAILURE);
            }
            
            costC = atoi(spis);
            //printf("Rodzaj: %c, ilosc: %d, wartosc: %d\n", rodzaj, ilosc, cena);
        }
        else{
            printf("Podano dane wedlug zlego schematu");
            exit(EXIT_FAILURE);
        }
        spis = strtok(NULL, korektor);
    }

    key_t shm_key = queue_key + getpid(); // unikatowe dla kazdego magazynu
    int shm_id = shmget(shm_key, sizeof(Warehouse), IPC_CREAT | 0666);
    if (shm_id == -1) {
        perror("shmget");
        exit(EXIT_FAILURE);
    }
    Warehouse *wh = (Warehouse*)shmat(shm_id, NULL, 0); // kurierzy widza to jako 1 pamiec!!
    if (wh == (void*)-1) {
        perror("shmat");
        exit(EXIT_FAILURE);
    }

    wh->stock[0] = stockA; wh->stock[1] = stockB; wh->stock[2] = stockC;
    wh->cost[0]  = costA;  wh->cost[1]  = costB;  wh->cost[2]  = costC;
    wh->earned_gld = 0;

    printf("[Magazyn %d] rozpoczal robote, stan początkowy: A=%d,B=%d,C=%d | cost(A=%d,B=%d,C=%d)\n",
           getpid(), wh->stock[0], wh->stock[1], wh->stock[2],
           wh->cost[0], wh->cost[1], wh->cost[2]);

    int semid = semget(shm_key, 1, IPC_CREAT | 0666); // kontrola dostepu
    if (semid == -1) {
        perror("semget");
        exit(EXIT_FAILURE);
    }

    if (semctl(semid, 0, SETVAL, 1) == -1) {
        perror("semctl SETVAL");
        exit(EXIT_FAILURE);
    }

    pid_t couriers[3];
    for (int i = 0; i < 3; i++){
        pid_t pid = fork(); // powolywanie kurierow do zycia
        if (pid == 0) {
            kurier_proces(msg_queue_id, wh, semid);
            exit(0);
        } else if (pid > 0) {
            couriers[i] = pid;
        } else {
            perror("fork");
            exit(EXIT_FAILURE);
        }
    }

    for (int i = 0; i < 3; i++){ // czekanie az kurierzy ze soba skoncza, aby 
        waitpid(couriers[i], NULL, 0); // magazyn tez ze soba skonczyl
    }

    printf("[Magazyn %d] sie wyczerpal. Stan końcowy: A=%d, B=%d, C=%d, EarnedGLD=%d\n",
           getpid(),
           wh->stock[0], wh->stock[1], wh->stock[2],
           wh->earned_gld);

    WarehouseDoneMsg done;
    done.mtype = 999;
    done.whichWarehouse = getpid();

    if (msgsnd(msg_queue_id, &done, sizeof(WarehouseDoneMsg) - sizeof(long), 0) == -1) {
        perror("msgsnd warehousedone");
    }

    shmdt(wh);
    shmctl(shm_id, IPC_RMID, NULL);
    semctl(semid, 0, IPC_RMID);

    return 0;
}
