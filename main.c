#include <stdlib.h>
#include <pthread.h>
#include <stdio.h>
#include "passa_tempo.h"
#include <stdbool.h>

//Estrutura de representação de um elemento da fila
typedef struct WaitNode {
    int gid;                //Id de grupo da thread
    pthread_cond_t cv;      //Condição usada apenas para essa thread ser acordada
    int chosen;             //Indicador de espera (0 = aguardando, 1 = selecionado para entrar)
    struct WaitNode* next;  //Ponteiro para o próximo elemento da fila
} WaitNode;

//Estrutura de representação da posição
typedef struct {
    pthread_mutex_t mutex;  //Protege o acesso à fila de espera e variáveis internas
    WaitNode* head;         //Elemento de início da fila
    WaitNode* tail;         //Elemento de fim da fila
    int occupied;           //Quantidade de threads dentro da posição/* quantas threads "dentro" (esperamos 2) */
} Position;

//Estrutura de representação de uma thread
typedef struct {
    int tid;            //Id da thread
    int gid;            //Id de grupo da thread
    int start_delay;    //Tempo de delay inicial da thread
    int k;              //Quantidade de posições que a thread vai passar
    int *pos;           //Vetor com as posições que a thread vai passar
    int *stay;          //Vetor com os tempos que a thread vai permanecer em cada posição
} ThreadPlan;

static Position *positions;
static int N_positions, N_threads;

//Função que vai realizar a leitura de todo o input e inicializar as estruturas de dados
ThreadPlan* read_input(pthread_t **th_out){
    if(scanf("%d %d", &N_positions, &N_threads) != 2){
        fprintf(stderr, "Erro ao ler N_positions e N_threads\n");
        exit(1);
    }

    positions = calloc(N_positions, sizeof(Position));
    if(!positions){ perror("calloc"); exit(1); }
    for(int i = 0; i < N_positions; ++i){
        pthread_mutex_init(&positions[i].mutex, NULL);
        positions[i].head = positions[i].tail = NULL;
        positions[i].occupied = 0;
    }

    ThreadPlan *plans = malloc(N_threads * sizeof(ThreadPlan));
    *th_out = malloc(N_threads * sizeof(pthread_t));

    for(int i = 0; i < N_threads; ++i){
        int tid, gid, start_delay, k;
        if(scanf("%d %d %d %d", &tid, &gid, &start_delay, &k) != 4){
            fprintf(stderr, "Erro leitura header thread %d\n", i);
            exit(1);
        }
        plans[i].tid = tid;
        plans[i].gid = gid;
        plans[i].start_delay = start_delay;
        plans[i].k = k;

        if(k > 0){
            plans[i].pos = malloc(k * sizeof(int));
            plans[i].stay = malloc(k * sizeof(int));
            if(!plans[i].pos || !plans[i].stay) { perror("malloc"); exit(1); }
        }else{
            plans[i].pos = NULL;
            plans[i].stay = NULL;
        }

        for(int j = 0; j < k; ++j){
            int raw_pos, dec;
            if(scanf("%d %d", &raw_pos, &dec) != 2){
                fprintf(stderr, "Erro lendo passo %d da thread %d\n", j, i);
                exit(1);
            }
            if(raw_pos < 1 || raw_pos > N_positions){
                fprintf(stderr, "Posição inválida %d (esperado 1..%d) para thread %d\n", raw_pos, N_positions, i);
                exit(1);
            }
            plans[i].pos[j] = raw_pos - 1;
            plans[i].stay[j] = dec;
        }
    }

    return plans;
}

//Função para liberar a memória alocada pelos elementos do programa
void free_resources(ThreadPlan *plans, pthread_t *th){
    for(int i = 0; i < N_threads; ++i){
        free(plans[i].pos);
        free(plans[i].stay);
    }

    free(plans);
    free(th);

    for(int i = 0; i < N_positions; ++i){
        pthread_mutex_destroy(&positions[i].mutex);
    }
    free(positions);
}

//Função para inserir um elemento no final da fila da posição
static void queue_push(Position* p, WaitNode* node){
    node->next = NULL;
    if(!p->tail) p->head = p->tail = node;
    else{
        p->tail->next = node;
        p->tail = node;
    }
}

//Função que remove um elemento da fila da posição
static void queue_remove(Position* p, WaitNode* prev, WaitNode* node){
    //Remove nó com prev conhecido (prev == NULL se for head) 
    if(prev) prev->next = node->next;
    else p->head = node->next;
    if(p->tail == node) p->tail = prev;
    node->next = NULL;
}

/* 
Função que vai tenta formar dupla na posição p:
    - Verifica se a posição está vazia (occupied == 0). 
    - Se houver na fila ao menos dois threads de grupos diferentes, 
    escolhe o primeiro da fila (i) e o primeiro após ele com gid diferente (j).
    - Remove ambos da fila, marca-os como chosen e acorda suas condições. 
    - Atualiza occupied=2 (posição ocupada pela dupla).
*/
static void try_form_pair(Position* p){
    if(p->occupied != 0) return;
    WaitNode* i = p->head;
    if(!i) return;

    WaitNode* prev_j = i;
    WaitNode* j = i->next;
    while(j && j->gid == i->gid){
        prev_j = j;
        j = j->next;
    }
    if(!j) return; //Sem par disponível

    //Remove j (usando prev_j), depois remove i (head)
    queue_remove(p, prev_j, j);
    queue_remove(p, NULL, i);

    i->chosen = 1;
    j->chosen = 1;
    p->occupied = 2;

    //Acorda as duas threads (cada ticket tem seu cond)
    pthread_cond_signal(&i->cv);
    pthread_cond_signal(&j->cv);
}

/*
Função para entrar em uma posição:
    - Cria um ticket (WaitNode) para representar a thread aguardando. 
    - Insere na fila da posição. 
    - Se possível formar dupla (com outra thread já esperando), chama try_form_pair. 
    - Bloqueia até ser escolhido (chosen=1). 
    - Após desbloquear, libera mutex e destrói ticket.
*/
void position_in(int gid, int pos_idx){
    Position *p = &positions[pos_idx];

    pthread_mutex_lock(&p->mutex);

    WaitNode* self = malloc(sizeof(WaitNode));
    if(!self) { perror("malloc"); exit(1); }
    self->gid = gid;
    self->chosen = 0;
    self->next = NULL;
    pthread_cond_init(&self->cv, NULL);

    queue_push(p, self);

    //Tenta formar par (caso já existisse outro adequado)
    try_form_pair(p);

    while(!self->chosen){
        //Bloqueia na cond da posição -> evita usar uma cond global que não distingue tickets)
        pthread_cond_wait(&self->cv, &p->mutex);
    }

    pthread_mutex_unlock(&p->mutex);

    //Ticket não é mais necessário
    pthread_cond_destroy(&self->cv);
    free(self);
}

/*
Função para sair de uma posição:    
    - Thread sai da posição, decrementa occupied. 
    - Se posição fica vazia (occupied==0), tenta formar próxima dupla (a partir dos que estão aguardando na fila).
*/
void position_out(int pos_idx){
    Position* p = &positions[pos_idx];
    pthread_mutex_lock(&p->mutex);

    if(p->occupied > 0) p->occupied--;
    if(p->occupied == 0){
        try_form_pair(p);
    }

    pthread_mutex_unlock(&p->mutex);
}

/*
Função que cada thread vai aplicar para executar sua movimentação:
    - Primeiro, dorme pelo atraso inicial (start_delay). 
    - Depois, tenta entrar na primeira posição (espera formar dupla). 
    - Chama passa_tempo() para simular o tempo gasto naquela posição. 
    - Para cada passo seguinte: 
        - Garante entrada na próxima posição (position_in). 
        - Só libera a posição anterior (position_out) depois de entrar na nova. 
        - Executa passa_tempo() novamente. 
    - No final, libera a última posição.
*/
void* thread_main(void *arg){
    ThreadPlan *tp = (ThreadPlan*)arg;

    if(tp->k <= 0) return NULL;

    //Delay inicial da thread
    struct timespec zzz;
    zzz.tv_sec  = tp->start_delay / 10;
    zzz.tv_nsec = (tp->start_delay % 10) * 100L * 1000000L;
    if(zzz.tv_nsec >= 1000000000L) zzz.tv_nsec = 999999999L;
    nanosleep(&zzz, NULL);

    //Primeira posição: espera formar dupla antes de sair desta função
    position_in(tp->gid, tp->pos[0]);
    passa_tempo(tp->tid, tp->gid, tp->pos[0] + 1, tp->stay[0]);

    for(int i = 1; i < tp->k; ++i){
        int prev = tp->pos[i-1];
        int next = tp->pos[i];

        position_in(tp->gid, next);  //Bloqueia até ser parte da dupla em next
        position_out(prev);          //Só libera prev depois de garantir entrada em next

        passa_tempo(tp->tid, tp->gid, next + 1, tp->stay[i]);
    }

    position_out(tp->pos[tp->k - 1]);
    return NULL;
}

int main(void){
    
    pthread_t *th;
    ThreadPlan *plans = read_input(&th);

    //função para zerar marcador de tempo
    inicia_tempo();

    //Criação das threads
    for(int i = 0; i < N_threads; ++i){
        if(pthread_create(&th[i], NULL, thread_main, &plans[i]) != 0){
            perror("pthread_create");
            exit(1);
        }
    }

    //Espera todas as threads terminarem
    for(int i = 0; i < N_threads; ++i){
        pthread_join(th[i], NULL);
    }

    free_resources(plans, th);
    
    return 0;
}
