#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/wait.h>
#include <errno.h>
#include <stdatomic.h>
#include "tabla.h"
#include "comandos.h"
#include "almacen.h"

/* kv: base de datos clave-valor en memoria con persistencia en disco.
   Uso: ./kv [fichero]   (por defecto "datos.db")

   - Lee comandos de stdin, uno por linea, y responde por stdout.
   - EXPORT programa args...: manda las claves ordenadas por un pipe a otro programa.
   - Ctrl+C guarda y sale limpiamente.
   - Un hilo guarda el fichero cada 5 segundos, con un mutex sobre la tabla. */

typedef struct {
    Tabla *t;
    const char *ruta;
    pthread_mutex_t *mutex;
    atomic_int *ejecutando;
} Contexto;

static volatile sig_atomic_t interruption = 0;

static void manejar_sigint(int signal_number)
{
    (void)signal_number;
    interruption = 1;
}

static void *hilo_autoguardado(void *arg)
{
    Contexto *ctx = arg;

    while (atomic_load(ctx->ejecutando)) {
        for (int i = 0; i < 5 && atomic_load(ctx->ejecutando); i++)
            sleep(1);

        if (atomic_load(ctx->ejecutando)) {
            pthread_mutex_lock(ctx->mutex);
            int resultado = almacen_guardar(ctx->t, ctx->ruta);
            pthread_mutex_unlock(ctx->mutex);
            if (resultado < 0)
                perror("Error en autoguardado");
        }
    }
    return NULL;
}

static int escribir_pipe(int fd, const char *texto, size_t longitud)
{
    while (longitud > 0) {
        ssize_t n = write(fd, texto, longitud);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0)
            return -1;
        texto += n;
        longitud -= (size_t)n;
    }
    return 0;
}

struct export_ctx {
    const char **claves;
    size_t capacidad;
    size_t cantidad;
};

static int comparar_claves(const void *a, const void *b)
{
    const char *const *ka = a;
    const char *const *kb = b;
    return strcmp(*ka, *kb);
}

static void recoger_clave_export(const char *clave, const char *valor, void *arg)
{
    (void)valor;
    struct export_ctx *ctx = arg;
    if (ctx->cantidad < ctx->capacidad)
        ctx->claves[ctx->cantidad++] = clave;
}

/* Devuelve 1 si la línea era EXPORT, 0 si era otro comando, -1 si falló. */
static int ejecutar_export(Tabla *t, const char *linea, pthread_mutex_t *mutex)
{
    char *copia = strdup(linea);
    if (!copia)
        return -1;

    size_t longitud = strlen(copia);
    while (longitud > 0 &&
           (copia[longitud - 1] == '\n' || copia[longitud - 1] == '\r'))
        copia[--longitud] = '\0';

    char *p = copia;
    while (*p == ' ' || *p == '\t')
        p++;
    char *comando = p;
    while (*p && *p != ' ' && *p != '\t')
        p++;
    if (*p)
        *p++ = '\0';

    if (strcmp(comando, "EXPORT") != 0) {
        free(copia);
        return 0;
    }

    char **args = calloc(strlen(p) / 2 + 2, sizeof(*args));
    if (!args) {
        free(copia);
        return -1;
    }

    size_t argc = 0;
    while (*p) {
        while (*p == ' ' || *p == '\t')
            p++;
        if (!*p)
            break;
        args[argc++] = p;
        while (*p && *p != ' ' && *p != '\t')
            p++;
        if (*p)
            *p++ = '\0';
    }
    args[argc] = NULL;

    if (argc == 0) {
        fprintf(stderr, "ERR sintaxis\n");
        free(args);
        free(copia);
        return 1;
    }

    pthread_mutex_lock(mutex);
    size_t cantidad = tabla_tamano(t);
    const char **claves = cantidad ? malloc(cantidad * sizeof(*claves)) : NULL;
    if (cantidad && !claves) {
        pthread_mutex_unlock(mutex);
        free(args);
        free(copia);
        return -1;
    }

    struct export_ctx ctx = {claves, cantidad, 0};
    tabla_recorrer(t, recoger_clave_export, &ctx);
    pthread_mutex_unlock(mutex);

    if (ctx.cantidad != cantidad) {
        free(claves);
        free(args);
        free(copia);
        return -1;
    }
    if (cantidad > 1)
        qsort(claves, cantidad, sizeof(*claves), comparar_claves);

    int fds[2];
    if (pipe(fds) < 0) {
        perror("pipe");
        free(claves);
        free(args);
        free(copia);
        return -1;
    }

    fflush(stdout);
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        close(fds[0]);
        close(fds[1]);
        free(claves);
        free(args);
        free(copia);
        return -1;
    }

    if (pid == 0) {
        close(fds[1]);
        if (dup2(fds[0], STDIN_FILENO) < 0) {
            _exit(126);
        }
        close(fds[0]);
        execvp(args[0], args);
        _exit(127);
    }

    close(fds[0]);
    int error = 0;
    for (size_t i = 0; i < cantidad && !error; i++) {
        if (escribir_pipe(fds[1], claves[i], strlen(claves[i])) < 0 ||
            escribir_pipe(fds[1], "\n", 1) < 0)
            error = 1;
    }

    if (close(fds[1]) < 0)
        error = 1;

    int status;
    pid_t espera;
    do {
        espera = waitpid(pid, &status, 0);
    } while (espera < 0 && errno == EINTR);
    if (espera < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
        error = 1;

    free(claves);
    free(args);
    free(copia);
    return error ? -1 : 1;
}

int main(int argc, char **argv)
{
    const char *ruta = argc > 1 ? argv[1] : "datos.db";
    Tabla *t = tabla_crear(16);
    if (!t)
        return 1;

    int cargadas = almacen_cargar(t, ruta);
    if (cargadas < 0) {
        perror("Error cargando la base de datos");
        tabla_destruir(t);
        return 1;
    }
    fprintf(stderr, "cargadas %d entradas de %s\n", cargadas, ruta);

    struct sigaction sa = {0};
    sa.sa_handler = manejar_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    if (sigaction(SIGINT, &sa, NULL) < 0) {
        perror("sigaction");
        tabla_destruir(t);
        return 1;
    }
    signal(SIGPIPE, SIG_IGN);

    pthread_mutex_t mutex;
    if (pthread_mutex_init(&mutex, NULL) != 0) {
        tabla_destruir(t);
        return 1;
    }

    atomic_int ejecutando;
    atomic_init(&ejecutando, 1);
    Contexto ctx = {t, ruta, &mutex, &ejecutando};

    /* El worker hereda SIGINT bloqueada; solo el hilo principal la recibe. */
    sigset_t conjunto, mascara_anterior;
    sigemptyset(&conjunto);
    sigaddset(&conjunto, SIGINT);
    if (pthread_sigmask(SIG_BLOCK, &conjunto, &mascara_anterior) != 0) {
        pthread_mutex_destroy(&mutex);
        tabla_destruir(t);
        return 1;
    }

    pthread_t thread_autosave;
    int error_hilo = pthread_create(&thread_autosave, NULL, hilo_autoguardado, &ctx);
    if (error_hilo != 0) {
        pthread_sigmask(SIG_SETMASK, &mascara_anterior, NULL);
        pthread_mutex_destroy(&mutex);
        tabla_destruir(t);
        return 1;
    }
    pthread_sigmask(SIG_SETMASK, &mascara_anterior, NULL);

    char *linea = NULL;
    size_t capacidad = 0;
    char out[1024];
    int es_tty = isatty(STDIN_FILENO);
    int leyendo = 1;
    int estado_salida = 0;

    if (es_tty) {
        printf("kv> ");
        fflush(stdout);
    }

    while (leyendo && !interruption) {
        errno = 0;
        ssize_t n = getline(&linea, &capacidad, stdin);
        if (n < 0) {
            if (interruption && errno == EINTR) {
                leyendo = 0;
            } else if (feof(stdin)) {
                leyendo = 0;
            } else {
                perror("Error leyendo de stdin");
                estado_salida = 1;
                leyendo = 0;
            }
            continue;
        }

        int export_resultado = ejecutar_export(t, linea, &mutex);
        if (export_resultado != 0) {
            if (export_resultado < 0)
                estado_salida = 1;
        } else {
            out[0] = '\0';
            pthread_mutex_lock(&mutex);
            int resultado = comando_ejecutar(t, linea, out, sizeof(out));
            pthread_mutex_unlock(&mutex);

            if (out[0] != '\0')
                printf("%s\n", out);

            if (resultado == 1)
                leyendo = 0;
        }

        if (leyendo && es_tty && !interruption) {
            printf("kv> ");
            fflush(stdout);
        }
    }

    atomic_store(&ejecutando, 0);
    pthread_join(thread_autosave, NULL);

    pthread_mutex_lock(&mutex);
    if (almacen_guardar(t, ruta) < 0) {
        perror("Error guardando la base de datos");
        estado_salida = 1;
    }
    pthread_mutex_unlock(&mutex);

    free(linea);
    pthread_mutex_destroy(&mutex);
    tabla_destruir(t);
    return estado_salida;
}
