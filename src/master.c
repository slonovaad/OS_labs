#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <signal.h>
#include <sys/types.h>
#include <zmq.h>

#define MASTER_ENDPOINT "tcp://127.0.0.1:5555"
#define WORKER_PATH "./worker"

#define BUFFER_SIZE 256
#define LINE_SIZE 1024

#define MAX_NODES 1024

#define REQUEST_TIMEOUT_MS 2000
#define POLL_TIMEOUT_MS 100

#define CREATE_DELAY_NS 100000000L

#define CMD_START "start"
#define CMD_STOP "stop"
#define CMD_TIME "time"
#define CMD_PING "ping"
#define CMD_EXIT "exit"

#define RESPONSE_OK "OK"
#define RESPONSE_PONG "PONG"


enum {
    PENDING_NONE = 0,
    PENDING_PING,
    PENDING_EXEC,
    PENDING_REMOVE
};


typedef struct Node {
    int id;
    pid_t pid;
    int pending;
    long long deadline_ms;
    struct Node *next;
} Node;

Node *nodes_head = NULL;

long long get_time_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}


Node *find_node(int id)
{
    Node *current = nodes_head;

    while (current != NULL) {
        if (current->id == id) {
            return current;
        }
        current = current->next;
    }

    return NULL;
}


Node *add_node(int id, pid_t pid)
{
    Node *node = malloc(sizeof(Node));
    if (node == NULL) {
        return NULL;
    }

    node->id = id;
    node->pid = pid;
    node->pending = PENDING_NONE;
    node->deadline_ms = 0;

    node->next = nodes_head;
    nodes_head = node;

    return node;
}

void remove_node(Node *node)
{
    if (node == NULL) {
        return;
    }

    /*
        Если удаляем первый узел.
    */
    if (nodes_head == node) {
        nodes_head = node->next;
        free(node);
        return;
    }

    Node *current = nodes_head;

    while (current != NULL) {
        if (current->next == node) {
            current->next = node->next;
            free(node);
            return;
        }

        current = current->next;
    }
}


int send_to_node(void *socket, int id, const char *text)
{
    char identity[64];

    int identity_len = snprintf(identity, sizeof(identity), "%d", id);
    if (identity_len <= 0) {
        return -1;
    }

    if (zmq_send(socket, identity, identity_len, ZMQ_SNDMORE) < 0) {
        return -1;
    }

    if (zmq_send(socket, text, strlen(text), 0) < 0) {
        return -1;
    }

    return 0;
}

void handle_timeout(Node *node)
{
    if (node == NULL) {
        return;
    }

    if (node->pending == PENDING_PING) {
        printf("Ok: 0\n");
        node->pending = PENDING_NONE;
    }
    else if (node->pending == PENDING_EXEC) {
        printf("Error:%d: Node is unavailable\n", node->id);
        node->pending = PENDING_NONE;
    }
    else if (node->pending == PENDING_REMOVE) {
        kill(node->pid, SIGKILL);
        printf("Error: Node is unavailable\n");
        remove_node(node);
    }

    fflush(stdout);
}

void check_timeouts(void)
{
    long long now = get_time_ms();

    Node *current = nodes_head;

    while (current != NULL) {
        Node *next = current->next;

        if (current->pending != PENDING_NONE && now >= current->deadline_ms) {
            handle_timeout(current);
        }

        current = next;
    }
}


void process_responses(void *socket)
{
    char identity[BUFFER_SIZE];
    char message[BUFFER_SIZE];

    int identity_len = zmq_recv(socket, identity, sizeof(identity) - 1, 0);
    if (identity_len < 0) {
        return;
    }

    if (identity_len >= (int)sizeof(identity)) {
        identity_len = (int)sizeof(identity) - 1;
    }

    identity[identity_len] = '\0';

    int message_len = zmq_recv(socket, message, sizeof(message) - 1, 0);
    if (message_len < 0) {
        return;
    }

    if (message_len >= (int)sizeof(message)) {
        message_len = (int)sizeof(message) - 1;
    }

    message[message_len] = '\0';

    int id = atoi(identity);
    Node *node = find_node(id);

    if (node == NULL) {
        return;
    }

    if (strcmp(message, RESPONSE_PONG) == 0) {
        if (node->pending == PENDING_PING) {
            printf("Ok: 1\n");
            node->pending = PENDING_NONE;
        }

        fflush(stdout);
        return;
    }

    if (strcmp(message, RESPONSE_OK) == 0) {
        if (node->pending == PENDING_EXEC) {
            printf("Ok:%d\n", node->id);
            node->pending = PENDING_NONE;
        }
        else if (node->pending == PENDING_REMOVE) {
            printf("Ok\n");
            remove_node(node);
        }

        fflush(stdout);
        return;
    }

    if (node->pending == PENDING_EXEC) {
        printf("Ok:%d: %s\n", node->id, message);
        node->pending = PENDING_NONE;
    }

    fflush(stdout);
}

void process_input(void *socket, const char *line, int *running)
{
    char command[64];

    if (sscanf(line, "%63s", command) != 1) {
        return;
    }

    if (strcmp(command, "create") == 0) {
        int id;

        if (sscanf(line, "%*s %d", &id) != 1) {
            printf("Error: Invalid command\n");
            fflush(stdout);
            return;
        }

        if (find_node(id) != NULL) {
            printf("Error: Already exists\n");
            fflush(stdout);
            return;
        }

        if (access(WORKER_PATH, X_OK) != 0) {
            printf("Error: Worker file not found\n");
            fflush(stdout);
            return;
        }

        pid_t pid = fork();

        if (pid < 0) {
            printf("Error: Cannot create process\n");
            fflush(stdout);
            return;
        }

        if (pid == 0) {
            char id_str[64];
            snprintf(id_str, sizeof(id_str), "%d", id);

            execl(WORKER_PATH, WORKER_PATH, id_str, (char *)NULL);
            _exit(EXIT_FAILURE);
        }

        
        struct timespec delay;
        delay.tv_sec = 0;
        delay.tv_nsec = CREATE_DELAY_NS;
        nanosleep(&delay, NULL);

        if (kill(pid, 0) != 0) {
            printf("Error: Worker did not start\n");
            fflush(stdout);
            return;
        }

        Node *node = add_node(id, pid);
        if (node == NULL) {
            kill(pid, SIGKILL);
            printf("Error: Cannot allocate memory\n");
            fflush(stdout);
            return;
        }

        printf("Ok: %d\n", (int)pid);
        fflush(stdout);

        return;
    }

    if (strcmp(command, "remove") == 0) {
        int id;

        if (sscanf(line, "%*s %d", &id) != 1) {
            printf("Error: Invalid command\n");
            fflush(stdout);
            return;
        }

        Node *node = find_node(id);

        if (node == NULL) {
            printf("Error: Not found\n");
            fflush(stdout);
            return;
        }

        if (send_to_node(socket, id, CMD_EXIT) != 0) {
            kill(node->pid, SIGKILL);
            remove_node(node);
            printf("Error: Node is unavailable\n");
            fflush(stdout);
            return;
        }

        node->pending = PENDING_REMOVE;
        node->deadline_ms = get_time_ms() + REQUEST_TIMEOUT_MS;

        return;
    }

    if (strcmp(command, "exec") == 0) {
        int id;
        char subcommand[64];

        if (sscanf(line, "%*s %d %63s", &id, subcommand) != 2) {
            printf("Error: Invalid command\n");
            fflush(stdout);
            return;
        }

        Node *node = find_node(id);

        if (node == NULL) {
            printf("Error:%d: Not found\n", id);
            fflush(stdout);
            return;
        }

        if (strcmp(subcommand, CMD_START) != 0 &&
            strcmp(subcommand, CMD_STOP) != 0 &&
            strcmp(subcommand, CMD_TIME) != 0) {
            printf("Error:%d: Unknown command\n", id);
            fflush(stdout);
            return;
        }

        if (send_to_node(socket, id, subcommand) != 0) {
            printf("Error:%d: Node is unavailable\n", id);
            fflush(stdout);
            return;
        }

        node->pending = PENDING_EXEC;
        node->deadline_ms = get_time_ms() + REQUEST_TIMEOUT_MS;

        return;
    }

    if (strcmp(command, "ping") == 0) {
        int id;

        if (sscanf(line, "%*s %d", &id) != 1) {
            printf("Error: Invalid command\n");
            fflush(stdout);
            return;
        }

        Node *node = find_node(id);

        if (node == NULL) {
            printf("Error: Not found\n");
            fflush(stdout);
            return;
        }

        if (send_to_node(socket, id, CMD_PING) != 0) {
            printf("Ok: 0\n");
            fflush(stdout);
            return;
        }

        node->pending = PENDING_PING;
        node->deadline_ms = get_time_ms() + REQUEST_TIMEOUT_MS;

        return;
    }
    if (strcmp(command, "exit") == 0) {
        *running = 0;
        return;
    }

    printf("Error: Unknown command\n");
    fflush(stdout);
}

int main(void)
{
    signal(SIGCHLD, SIG_IGN);

    void *context = zmq_ctx_new();
    if (context == NULL) {
        fprintf(stderr, "Failed to create ZeroMQ context\n");
        return EXIT_FAILURE;
    }

    void *router = zmq_socket(context, ZMQ_ROUTER);
    if (router == NULL) {
        fprintf(stderr, "Failed to create ZeroMQ socket\n");
        zmq_ctx_term(context);
        return EXIT_FAILURE;
    }

    if (zmq_bind(router, MASTER_ENDPOINT) != 0) {
        fprintf(stderr, "Failed to bind to %s\n", MASTER_ENDPOINT);
        zmq_close(router);
        zmq_ctx_term(context);
        return EXIT_FAILURE;
    }

    int linger = 0;
    zmq_setsockopt(router, ZMQ_LINGER, &linger, sizeof(linger));

    int running = 1;

    while (running) {
        check_timeouts();

        zmq_pollitem_t items[2];

        items[0].socket = router;
        items[0].fd = 0;
        items[0].events = ZMQ_POLLIN;
        items[0].revents = 0;

        items[1].socket = NULL;
        items[1].fd = STDIN_FILENO;
        items[1].events = ZMQ_POLLIN;
        items[1].revents = 0;

        int rc = zmq_poll(items, 2, POLL_TIMEOUT_MS);
        if (rc < 0) {
            break;
        }

        if (items[0].revents & ZMQ_POLLIN) {
            process_responses(router);
        }

        if (items[1].revents & ZMQ_POLLIN) {
            char line[LINE_SIZE];

            if (fgets(line, sizeof(line), stdin) == NULL) {
                break;
            }

            process_input(router, line, &running);
        }
    }

    Node *current = nodes_head;

    while (current != NULL) {
        Node *next = current->next;

        kill(current->pid, SIGKILL);
        free(current);

        current = next;
    }

    nodes_head = NULL;

    zmq_close(router);
    zmq_ctx_term(context);

    return EXIT_SUCCESS;
}