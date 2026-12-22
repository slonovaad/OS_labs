#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zmq.h>


#define MASTER_ENDPOINT "tcp://127.0.0.1:5555"

#define BUFFER_SIZE 256


#define CMD_START "start"
#define CMD_STOP "stop"
#define CMD_TIME "time"
#define CMD_PING "ping"
#define CMD_EXIT "exit"

#define RESPONSE_OK "OK"
#define RESPONSE_PONG "PONG"
#define RESPONSE_ERR "ERROR"


typedef struct {
    int running;
    long long accumulated_ms;
    long long start_time_ms;
} Timer;


long long get_time_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

void timer_start(Timer *t)
{
    if (t->running == 0) {
        t->start_time_ms = get_time_ms();
        t->running = 1;
    }
}

void timer_stop(Timer *t)
{
    if (t->running == 1) {
        long long now = get_time_ms();

        t->accumulated_ms += now - t->start_time_ms;
        t->running = 0;
    }
}


long long timer_time(Timer *t)
{
    long long result = t->accumulated_ms;

    if (t->running == 1) {
        long long now = get_time_ms();
        result += now - t->start_time_ms;
    }

    return result;
}

void handle_command(Timer *t, const char *command, char *response, size_t response_size)
{
    if (strcmp(command, CMD_START) == 0) {
        timer_start(t);
        snprintf(response, response_size, "%s", RESPONSE_OK);
    }
    else if (strcmp(command, CMD_STOP) == 0) {
        timer_stop(t);
        snprintf(response, response_size, "%s", RESPONSE_OK);
    }
    else if (strcmp(command, CMD_TIME) == 0) {
        long long ms = timer_time(t);
        snprintf(response, response_size, "%lld", ms);
    }
    else if (strcmp(command, CMD_PING) == 0) {
        snprintf(response, response_size, "%s", RESPONSE_PONG);
    }
    else if (strcmp(command, CMD_EXIT) == 0) {
        snprintf(response, response_size, "%s", RESPONSE_OK);
    }
    else {
        snprintf(response, response_size, "%s", RESPONSE_ERR);
    }
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <id>\n", argv[0]);
        return EXIT_FAILURE;
    }

    int id = atoi(argv[1]);


    char identity[64];
    snprintf(identity, sizeof(identity), "%d", id);

    Timer timer;
    timer.running = 0;
    timer.accumulated_ms = 0;
    timer.start_time_ms = 0;

    void *context = zmq_ctx_new();
    if (context == NULL) {
        fprintf(stderr, "Failed to create ZeroMQ context\n");
        return EXIT_FAILURE;
    }

    void *socket = zmq_socket(context, ZMQ_DEALER);
    if (socket == NULL) {
        fprintf(stderr, "Failed to create ZeroMQ socket\n");
        zmq_ctx_term(context);
        return EXIT_FAILURE;
    }

    int rc = zmq_setsockopt(socket, ZMQ_IDENTITY, identity, strlen(identity));
    if (rc != 0) {
        fprintf(stderr, "Failed to set socket identity\n");
        zmq_close(socket);
        zmq_ctx_term(context);
        return EXIT_FAILURE;
    }

    rc = zmq_connect(socket, MASTER_ENDPOINT);
    if (rc != 0) {
        fprintf(stderr, "Failed to connect to master\n");
        zmq_close(socket);
        zmq_ctx_term(context);
        return EXIT_FAILURE;
    }

    char buffer[BUFFER_SIZE];
    char response[BUFFER_SIZE];

    while (1) {
        int received = zmq_recv(socket, buffer, sizeof(buffer) - 1, 0);
        if (received < 0) {
            break;
        }

        if (received >= (int)sizeof(buffer)) {
            received = (int)sizeof(buffer) - 1;
        }
        buffer[received] = '\0';

        handle_command(&timer, buffer, response, sizeof(response));

        rc = zmq_send(socket, response, strlen(response), 0);
        if (rc < 0) {
            break;
        }

        if (strcmp(buffer, CMD_EXIT) == 0) {
            break;
        }
    }

    zmq_close(socket);
    zmq_ctx_term(context);

    return EXIT_SUCCESS;
}