#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/stat.h>

#define MAX 3

typedef struct {
    long mtype; // 1
    int zamowienie_id;
    int zasoby[MAX];
} OrderMsg;

typedef struct {
    long mtype;  // 2
    int order_id;
    int total_GLD;
} CompletedMsg;

typedef struct {
    long mtype; // 999
    int whichWarehouse; 
} WarehouseDoneMsg;

int poprawnosc(char* k, char* l, char* a, char* b, char* c){
    char *tester;
    long test;
    //printf("%s",k);
    test = strtol(k, &tester, 10);
    if (*tester != '\0'){
        printf("Zle podano klucz\n");
        return 0;
    }else{
        test = strtol(l, &tester, 10);
        if (*tester != '\0'){
            printf("Zle podano ilosc zamowien\n");
            return 0;
        }else{
            test = strtol(a, &tester, 10);
            if (*tester != '\0'){
                printf("Zle podano ilosc maksymalnego surowca A per zamowienie\n");
                return 0;
            }else{
                test = strtol(b, &tester, 10);
                if (*tester != '\0'){
                    printf("Zle podano ilosc maksymalnego surowca B per zamowienie\n");
                    return 0;
                }else{
                    test = strtol(c, &tester, 10);
                    if (*tester != '\0'){
                        printf("Zle podano ilosc maksymalnego surowca C per zamowienie\n");
                        return 0;
                    }else{
                        return 1;
                    }
                }
            }
        }
    }
}

void generator_zamowien(int msg_queue_id, int liczba_z, int maxA, int maxB, int maxC){
    srand(time(NULL));
    for (int i = 0; i < liczba_z; i++){
        OrderMsg nowe;
        nowe.mtype = 1; // 1
        nowe.zamowienie_id = i + 1;
        nowe.zasoby[0] = rand() % (maxA + 1);
        nowe.zasoby[1] = rand() % (maxB + 1);
        nowe.zasoby[2] = rand() % (maxC + 1);

        if (msgsnd(msg_queue_id, &nowe, sizeof(OrderMsg) - sizeof(long), 0) == -1){
            perror("msgsnd zamowienie");
            exit(EXIT_FAILURE);
        }

        printf("[Dyspozytornia] Wyslala zamówienie nr %d: A=%d, B=%d, C=%d\n",
               nowe.zamowienie_id, nowe.zasoby[0], nowe.zasoby[1], nowe.zasoby[2]);
        usleep(100000);
    }
}

int main(int argc, char *argv[]) {
    if (argc != 6){
        printf("Podano zla ilosc argumentow w ilosci %d, a ma byc 5\n", argc-1);
        exit(EXIT_FAILURE);
    }
    if (!poprawnosc(argv[1], argv[2], argv[3], argv[4], argv[5])){
        exit(EXIT_FAILURE);
    }

    key_t klucz = (key_t)atoi(argv[1]);
    int ilosc_zam = atoi(argv[2]);
    int max_A = atoi(argv[3]);
    int max_B = atoi(argv[4]);
    int max_C = atoi(argv[5]);

    int msg_queue_id = msgget(klucz, IPC_CREAT | 0666);
    if (msg_queue_id == -1){
        perror("msgget");
        exit(EXIT_FAILURE);
    }

    printf("[Dyspozytornia] zaczela robote, kolejka nr msgqid=%d\n", msg_queue_id);
    generator_zamowien(msg_queue_id, ilosc_zam, max_A, max_B, max_C);

    int total_GLD = 0;
    int done_warehouses = 0;
    while (done_warehouses < 3) { // czekanie na zamkniecie magazynow
        {
            CompletedMsg cm;
            ssize_t n = msgrcv(msg_queue_id, &cm, sizeof(cm) - sizeof(long), 2, IPC_NOWAIT);
            if (n != -1) {
                total_GLD += cm.total_GLD;
                //printf("Zamówienie %d zrealizowane, koszt=%d, suma=%d\n",
                //    cm.order_id, cm.total_GLD, total_GLD);
            }
        }

        {
            WarehouseDoneMsg wd;
            ssize_t n = msgrcv(msg_queue_id, &wd, sizeof(wd) - sizeof(long), 999, IPC_NOWAIT);
            if (n != -1) {
                done_warehouses++;
                printf("Magazyn skonczyl ze soba, done_warehouses=%d\n", done_warehouses);
            }
        }
        usleep(200000);
    }
    printf("Wszystkie magazyny zamknięte, zapłacono w sumie %d\n", total_GLD);
    if (msgctl(msg_queue_id, IPC_RMID, NULL) == -1) {
        perror("msgctl(IPC_RMID)");
    }
    return 0;
}
