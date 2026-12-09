#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include "almacen.h"

static int escribir_todo(int fd, const void *buffer, size_t longitud)
{
    const char *ptr = buffer;
    size_t restantes = longitud;
    while (restantes > 0) {
        ssize_t escritos = write(fd, ptr, restantes);
        if (escritos < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (escritos == 0)
            return -1;
        ptr += escritos;
        restantes -= (size_t)escritos;
    }
    return 0;
}

struct guardar_ctx {
    int fd;
    int error;
};

static void escribir_entrada(const char *clave, const char *valor, void *arg)
{
    struct guardar_ctx *ctx = arg;
    if (ctx->error)
        return;

    if (escribir_todo(ctx->fd, clave, strlen(clave)) < 0 ||
        escribir_todo(ctx->fd, "\t", 1) < 0 ||
        escribir_todo(ctx->fd, valor, strlen(valor)) < 0 ||
        escribir_todo(ctx->fd, "\n", 1) < 0)
        ctx->error = 1;
}

int almacen_guardar(const Tabla *t, const char *ruta)
{
    if (!t || !ruta || *ruta == '\0')
        return -1;

    size_t len = strlen(ruta);
    if (len > SIZE_MAX - sizeof(".tmp"))
        return -1;

    char *ruta_tmp = malloc(len + sizeof(".tmp"));
    if (!ruta_tmp)
        return -1;
    memcpy(ruta_tmp, ruta, len);
    memcpy(ruta_tmp + len, ".tmp", sizeof(".tmp"));

    int fd = open(ruta_tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        free(ruta_tmp);
        return -1;
    }

    struct guardar_ctx ctx = {fd, 0};
    tabla_recorrer(t, escribir_entrada, &ctx);

    int error = ctx.error;
    if (close(fd) < 0)
        error = 1;

    if (!error && rename(ruta_tmp, ruta) < 0)
        error = 1;
    if (error)
        unlink(ruta_tmp);

    free(ruta_tmp);
    return error ? -1 : 0;
}

static int reservar(char **buffer, size_t *capacidad, size_t necesario)
{
    if (necesario <= *capacidad)
        return 0;

    size_t nueva = *capacidad ? *capacidad : 64;
    while (nueva < necesario) {
        if (nueva > SIZE_MAX / 2) {
            nueva = necesario;
            break;
        }
        nueva *= 2;
    }

    char *temp = realloc(*buffer, nueva);
    if (!temp)
        return -1;
    *buffer = temp;
    *capacidad = nueva;
    return 0;
}

static int guardar_linea(Tabla *t, char **clave, size_t *cap_clave,
                         size_t len_clave, char **valor, size_t *cap_valor,
                         size_t len_valor, int tiene_tab)
{
    if (!tiene_tab || len_clave == 0)
        return 0;

    if (reservar(clave, cap_clave, len_clave + 1) < 0 ||
        reservar(valor, cap_valor, len_valor + 1) < 0)
        return -1;

    (*clave)[len_clave] = '\0';
    (*valor)[len_valor] = '\0';
    if (tabla_poner(t, *clave, *valor) < 0)
        return -1;
    return 1;
}

int almacen_cargar(Tabla *t, const char *ruta)
{
    if (!t || !ruta)
        return -1;

    int fd = open(ruta, O_RDONLY);
    if (fd < 0)
        return errno == ENOENT ? 0 : -1;

    char *clave = NULL, *valor = NULL;
    size_t cap_clave = 0, cap_valor = 0;
    size_t len_clave = 0, len_valor = 0;
    int tiene_tab = 0;
    int cargadas = 0;
    char buffer[4096];
    ssize_t n;

    for (;;) {
        n = read(fd, buffer, sizeof(buffer));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;

        for (ssize_t i = 0; i < n; i++) {
            char c = buffer[i];

            if (c == '\n') {
                int resultado = guardar_linea(t, &clave, &cap_clave, len_clave,
                                              &valor, &cap_valor, len_valor, tiene_tab);
                if (resultado < 0) {
                    free(clave); free(valor); close(fd);
                    return -1;
                }
                cargadas += resultado;
                len_clave = len_valor = 0;
                tiene_tab = 0;
                continue;
            }

            if (!tiene_tab && c == '\t') {
                tiene_tab = 1;
                continue;
            }

            if (!tiene_tab) {
                if (reservar(&clave, &cap_clave, len_clave + 1) < 0) {
                    free(clave); free(valor); close(fd);
                    return -1;
                }
                clave[len_clave++] = c;
            } else {
                if (reservar(&valor, &cap_valor, len_valor + 1) < 0) {
                    free(clave); free(valor); close(fd);
                    return -1;
                }
                valor[len_valor++] = c;
            }
        }
    }

    if (n < 0) {
        free(clave); free(valor); close(fd);
        return -1;
    }

    /* Acepta también una última entrada que no termine en salto de línea. */
    if (len_clave || len_valor || tiene_tab) {
        int resultado = guardar_linea(t, &clave, &cap_clave, len_clave,
                                      &valor, &cap_valor, len_valor, tiene_tab);
        if (resultado < 0) {
            free(clave); free(valor); close(fd);
            return -1;
        }
        cargadas += resultado;
    }

    free(clave);
    free(valor);
    if (close(fd) < 0)
        return -1;
    return cargadas;
}
